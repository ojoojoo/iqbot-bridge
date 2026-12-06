/*
  robot.cpp  -  implementation of the I-Droid:01 link
*/

#include "robot.h"

Robot robot;

/* ------------------------------------------------------------------ */
/* plumbing                                                            */
/* ------------------------------------------------------------------ */

void Robot::begin() {
  if (started) return;
  /* Master mode, and BLE switched off: we only ever initiate, and the
     robot is a Bluetooth 1.x device that knows nothing about LE. */
  if (!bt.begin("IQbot-Bridge", true, true)) {
    err = "Bluetooth stack failed to start";
    return;
  }
  /* The robot predates Secure Simple Pairing. Legacy pairing with a
     fixed PIN of 0000 is the only thing it will accept. */
  bt.disableSSP();
  bt.setPin("0000", 4);
  bt.setTimeout(50);
  started = true;
}

void Robot::suspendRadio() {
  if (!started) return;
  if (linked) disconnect();
  bt.end();
  started = false;
  linked = false;
  grantedCaps = 0;
  /* Bluedroid holds a large slab of heap as well as the radio, so this
     frees both. Give the stack a moment to actually let go. */
  delay(250);
}

void Robot::fail(const String &why) {
  err = why;
  if (linked) {
    linked = false;
    bt.disconnect();
  }
}

bool Robot::send(const uint8_t *b, size_t n) {
  if (!linked) { err = "not connected"; return false; }
  if (bt.write(b, n) != n) { fail("write failed - link dropped"); return false; }
  bt.flush();
  return true;
}

int Robot::readByte(uint32_t deadline) {
  for (;;) {
    if (bt.available()) {
      int v = bt.read();
      if (v >= 0) return v;
    }
    if (!bt.connected()) return -2;
    if ((int32_t)(millis() - deadline) >= 0) return -1;
    delay(1);
  }
}

bool Robot::readExact(uint8_t *dst, size_t n, uint32_t deadline) {
  for (size_t i = 0; i < n; i++) {
    int v = readByte(deadline);
    if (v < 0) return false;
    dst[i] = (uint8_t)v;
  }
  return true;
}

void Robot::clearFlags() {
  regCount = 0;
  sawWriteOk = sawWriteErr = sawReadErr = false;
  sawFileResult = sawFileData = sawDirEntry = false;
  fileStatus = 0xFF;
  fileChunk = "";
  dirName = "";
}

/* ------------------------------------------------------------------ */
/* one chunk, mirroring ChunkReader.receiveChunk                       */
/* ------------------------------------------------------------------ */

bool Robot::recvChunk(uint32_t deadline) {
  int id = readByte(deadline);
  if (id < 0) return false;

  uint8_t b2[2], b3[3];

  switch ((uint8_t)id) {
    case PING: {
      uint8_t pong = PONG;
      bt.write(&pong, 1);
      bt.flush();
      return true;
    }
    case PONG:
      return true;

    case SETUP:
      if (!readExact(b2, 2, deadline)) return false;
      grantedCaps = b2[0];
      grantedSpeed = 9600UL * b2[1];
      sawSetup = true;
      return true;

    /* Video replies are fixed length, so they can be consumed safely
       even though this bridge never streams. A VIDEO_BLOCK cannot be:
       its length is only known from a start we never sent. */
    case VIDEO_CONFIG:
      return readExact(b3, 3, deadline);
    case VIDEO_START:
      return readExact(b2, 2, deadline);
    case VIDEO_STOP:
      return true;
    case VIDEO_BLOCK:
      fail("unexpected video block - stream out of sync");
      return false;

    case INTERNAL_DATA1: {
      int v = readByte(deadline);
      if (v < 0) return false;
      regData[0] = (uint8_t)v;
      regCount = 1;
      return true;
    }
    case INTERNAL_DATA2:
      if (!readExact(b2, 2, deadline)) return false;
      regData[0] = b2[0]; regData[1] = b2[1];
      regCount = 2;
      return true;
    case INTERNAL_DATA3:
      if (!readExact(b3, 3, deadline)) return false;
      regData[0] = b3[0]; regData[1] = b3[1]; regData[2] = b3[2];
      regCount = 3;
      return true;

    case INTERNAL_READERR:  sawReadErr = true;  return true;
    case INTERNAL_WRITEOK:  sawWriteOk = true;  return true;
    case INTERNAL_WRITEERR: sawWriteErr = true; return true;

    case FILE_RESULT:
      if (!readExact(b2, 2, deadline)) return false;
      fileToken = b2[0];
      fileStatus = b2[1];
      sawFileResult = true;
      return true;

    case DIR_ENTRY: {
      if (!readExact(b3, 3, deadline)) return false;
      dirFlag = b3[0];
      dirType = b3[1];
      uint8_t len = b3[2];
      dirName = "";
      if (dirFlag > 0 && len > 0) {
        for (uint8_t i = 0; i < len; i++) {
          int v = readByte(deadline);
          if (v < 0) return false;
          dirName += (char)v;
        }
      }
      sawDirEntry = true;
      return true;
    }

    case FILE_DATA: {
      if (!readExact(b3, 3, deadline)) return false;
      fileToken = b3[0];
      uint16_t len = (uint16_t)b3[1] | ((uint16_t)b3[2] << 8);
      fileChunk = "";
      fileChunk.reserve(len);
      for (uint16_t i = 0; i < len; i++) {
        int v = readByte(deadline);
        if (v < 0) return false;
        fileChunk += (char)v;
      }
      sawFileData = true;
      return true;
    }

    /* Anything else carries an unknown payload length, so the stream is
       no longer parseable. */
    default:
      fail("unknown chunk " + String(id) + " - stream out of sync");
      return false;
  }
}

void Robot::pump() {
  if (!linked) return;
  if (!bt.connected()) {
    drops++;
    fail("link dropped by the robot");
    return;
  }

  /* Answer anything the robot volunteered (only PING, in practice). */
  while (bt.available()) {
    if (!recvChunk(millis() + 200)) return;
  }

  /* Release the link when nobody is driving, so the Android app and the
     PC remote can still have the robot without power-cycling this board.
     The robot only accepts one connection at a time. */
  if (idleMs && (millis() - lastUse) > idleMs) {
    releases++;
    disconnect();
    err = "released the link after being idle";
  }
}

/* ------------------------------------------------------------------ */
/* discovery and connection                                            */
/* ------------------------------------------------------------------ */

int Robot::scan(uint32_t ms) {
  begin();
  if (!started) return -1;
  if (linked) { err = "already connected - disconnect first"; return -1; }
  BTScanResults *res = bt.discover(ms);
  if (!res) { err = "discovery failed to start"; return -1; }
  return res->getCount();
}

bool Robot::scanResult(int i, String &name, String &addr) {
  BTScanResults *res = bt.getScanResults();
  if (!res || i < 0 || i >= res->getCount()) return false;
  BTAdvertisedDevice *d = res->getDevice(i);
  if (!d) return false;
  name = d->getName().c_str();
  addr = d->getAddress().toString().c_str();
  return true;
}

static bool parseMac(const String &s, uint8_t out[6]) {
  int v[6];
  if (sscanf(s.c_str(), "%x:%x:%x:%x:%x:%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) {
    return false;
  }
  for (int i = 0; i < 6; i++) {
    if (v[i] < 0 || v[i] > 255) return false;
    out[i] = (uint8_t)v[i];
  }
  return true;
}

bool Robot::connectTo(const String &addr) {
  begin();
  if (!started) return false;
  if (linked) return true;

  uint8_t mac[6];
  if (!parseMac(addr, mac)) { err = "bad address: " + addr; return false; }

  /* The robot is a 2006 Bluetooth 1.x device behind a PIN, and the core's
     SPP stack is compiled with SSP support, which is known to upset old
     peers. Try the strict path first, then loosen: SDP-discovered channel
     with authentication, then the robot's documented channel 1, then
     channel 1 with no security at all. */
  struct { int channel; esp_spp_sec_t sec; const char *what; } attempts[] = {
    { 0, (esp_spp_sec_t)(ESP_SPP_SEC_ENCRYPT | ESP_SPP_SEC_AUTHENTICATE), "SDP channel, authenticated" },
    { 1, (esp_spp_sec_t)(ESP_SPP_SEC_ENCRYPT | ESP_SPP_SEC_AUTHENTICATE), "channel 1, authenticated" },
    { 1, ESP_SPP_SEC_NONE,                                                "channel 1, no security" },
  };

  /* Walk the whole ladder, unless a previous connect told us which rung
     works - then try only that one, so a robot that is switched off
     costs six seconds of blocked web server instead of eighteen. */
  const size_t total = sizeof(attempts) / sizeof(attempts[0]);
  size_t first = 0, count = total;
  bool narrowed = false;
  if (preferredAttempt >= 0 && (size_t)preferredAttempt < total) {
    first = (size_t)preferredAttempt;
    count = 1;
    narrowed = true;
  }

  for (size_t k = 0; k < count; k++) {
    size_t a = first + k;
    if (bt.connect(mac, attempts[a].channel, attempts[a].sec, ESP_SPP_ROLE_MASTER)
        && bt.connected(2500)) {
      linked = true;
      lastGood = (int)a;
      err = String("RFCOMM up (") + attempts[a].what + ")";
      break;
    }
    bt.disconnect();
    delay(250);
  }

  if (!linked) {
    /* If the shortcut failed, forget it so the next attempt tries
       everything again rather than being stuck on a bad guess. */
    if (narrowed) preferredAttempt = -1;
    err = "could not open RFCOMM to " + addr;
    return false;
  }

  peer = addr;
  lastUse = millis();
  sawSetup = false;
  grantedCaps = 0;

  /* [3][capabilityMask][speed / 9600] */
  uint8_t setup[3] = { SETUP, WANT_CAPS, (uint8_t)(LINK_SPEED / 9600) };
  if (!send(setup, 3)) return false;

  uint32_t deadline = millis() + HANDSHAKE_TIMEOUT_MS;
  while (!sawSetup) {
    if (!recvChunk(deadline)) {
      fail("robot did not answer SETUP within "
           + String(HANDSHAKE_TIMEOUT_MS) + " ms");
      return false;
    }
  }

  if (!(grantedCaps & CAP_TRANSFER)) {
    err = "connected, but the robot withheld TRANSFER - file tools are off";
  } else {
    err = "connected, caps 0x" + String(grantedCaps, HEX);
  }
  return true;
}

void Robot::disconnect() {
  if (!linked) return;
  uint8_t d = DISCONNECT;
  bt.write(&d, 1);
  bt.flush();
  delay(50);
  bt.disconnect();
  linked = false;
  grantedCaps = 0;
}

/* ------------------------------------------------------------------ */
/* registers                                                           */
/* ------------------------------------------------------------------ */

bool Robot::writeReg(uint8_t module, uint8_t reg, const uint8_t *vals, uint8_t n) {
  if (n < 1 || n > 3) { err = "bad register width"; return false; }
  touch();
  clearFlags();
  err = "";  /* so a success never reports the previous call's message */

  uint8_t pkt[5];
  pkt[0] = (n == 1) ? INTERNAL_WRITE1 : (n == 2 ? INTERNAL_WRITE2 : INTERNAL_WRITE3);
  pkt[1] = regaddr(module, reg);
  for (uint8_t i = 0; i < n; i++) pkt[2 + i] = vals[i];
  if (!send(pkt, 2 + n)) return false;

  uint32_t deadline = millis() + REG_TIMEOUT_MS;
  while (!sawWriteOk && !sawWriteErr) {
    if (!recvChunk(deadline)) {
      fail("no answer to write " + String(module) + "/" + String(reg));
      return false;
    }
  }
  if (sawWriteErr) {
    err = "robot refused write " + String(module) + "/" + String(reg);
    return false;
  }
  return true;
}

bool Robot::readReg(uint8_t module, uint8_t reg, uint8_t n, uint8_t *out) {
  if (n < 1 || n > 3) { err = "bad register width"; return false; }
  touch();
  clearFlags();
  err = "";

  uint8_t pkt[2];
  pkt[0] = (n == 1) ? INTERNAL_READ1 : (n == 2 ? INTERNAL_READ2 : INTERNAL_READ3);
  pkt[1] = regaddr(module, reg);
  if (!send(pkt, 2)) return false;

  uint32_t deadline = millis() + REG_TIMEOUT_MS;
  while (regCount == 0 && !sawReadErr) {
    if (!recvChunk(deadline)) {
      fail("no answer to read " + String(module) + "/" + String(reg));
      return false;
    }
  }
  if (sawReadErr) {
    err = "robot refused read " + String(module) + "/" + String(reg);
    return false;
  }
  for (uint8_t i = 0; i < n && i < regCount; i++) out[i] = regData[i];
  return true;
}

/* ------------------------------------------------------------------ */
/* high level helpers, semantics from KeyboardCanvas.keyPushed         */
/* ------------------------------------------------------------------ */

static uint8_t clampTo(int v, int lo, int hi) {
  return (uint8_t)(v < lo ? lo : (v > hi ? hi : v));
}

bool Robot::drive(bool forward, uint8_t speed) {
  return writeReg(MOD_BASE, forward ? BASE_FORWARD : BASE_BACKWARD, speed);
}

bool Robot::curve(bool forward, uint8_t turn) {
  return writeReg(MOD_BASE, forward ? BASE_ROTATE_FWD_CW : BASE_ROTATE_BWD_CCW, turn);
}

bool Robot::spin(bool clockwise, uint8_t amount) {
  return writeReg(MOD_BASE, clockwise ? BASE_ROTATE_FWD_CW : BASE_ROTATE_BWD_CCW, amount);
}

bool Robot::headTilt(bool up, uint8_t pos) {
  return writeReg(MOD_HEAD, up ? HEAD_TILT_UP : HEAD_TILT_DOWN,
                  clampTo(pos, 0, HEAD_TILT_MAX));
}

bool Robot::headPan(bool left, uint8_t pos) {
  return writeReg(MOD_HEAD, left ? HEAD_PAN_LEFT : HEAD_PAN_RIGHT,
                  clampTo(pos, 0, HEAD_PAN_MAX));
}

bool Robot::message(uint8_t action, uint8_t slot) {
  return writeReg(MOD_VOICE, VOICE_MESSAGE, (uint8_t)(action | (slot & MSG_MASK)));
}

bool Robot::speakTemperature() {
  uint8_t t = 0;
  if (!readReg(MOD_ARMS, ARMS_TEMPERATURE, 1, &t)) return false;
  return writeReg(MOD_VOICE, VOICE_TEMPERATURE, t);
}

bool Robot::batteries(int &mind, int &body) {
  uint8_t a = 0, b = 0;
  if (!readReg(MOD_MOTHERBOARD, MB_BATTERY_MIND, 1, &a)) return false;
  if (!readReg(MOD_MOTHERBOARD, MB_BATTERY_BODY, 1, &b)) return false;
  mind = a;
  body = b;
  return true;
}

bool Robot::temperature(int &celsius) {
  uint8_t t = 0;
  if (!readReg(MOD_ARMS, ARMS_TEMPERATURE, 1, &t)) return false;
  celsius = t;
  return true;
}

/* A multi-byte read returns consecutive registers, not several bytes of
   one register: INTERNAL_READ3 at 2/7 comes back as 2/7, 2/8, 2/9. That
   was found by reading 2/7 three wide and seeing the hip position from
   2/9 fall out of the end of it. So all three ultrasounds arrive in one
   round trip instead of three. */
bool Robot::sonar(int &l, int &c, int &r) {
  /* The ultrasound registers latch a figure when the sensor pings and
     read back zero in between, so a single read catches a live value
     only about a third of the time. Sample a few times and keep the
     most recent non-zero per channel. Zero after all of that really
     does mean nothing within range, rather than a missed window.

     This cost an earlier version of this file a wrong conclusion: with
     an empty room in front of the robot every read returned zero, and
     the obvious - and incorrect - reading of that was that the sonar
     did not work through the register path at all. */
  l = c = r = 0;
  bool answered = false;
  for (int i = 0; i < 6; i++) {
    uint8_t v[3] = { 0, 0, 0 };
    if (!readReg(MOD_BASE, BASE_ULTRASOUND1, 3, v)) return answered;
    answered = true;
    if (v[0]) l = v[0];
    if (v[1]) c = v[1];
    if (v[2]) r = v[2];
    if (i < 5) delay(40);
  }
  return true;
}

/* ------------------------------------------------------------------ */
/* chest display                                                       */
/*                                                                     */
/* Not a register write. The Android app sends this exact byte run and  */
/* then shows it with register 3/13 = 17; it is reproduced verbatim so  */
/* the two clients behave identically. The raw runs provoke their own   */
/* acknowledgements, which are drained before the final write so its    */
/* wait does not latch onto a stale one.                               */
/* ------------------------------------------------------------------ */

static void pad16(const String &s, uint8_t *out) {
  for (int i = 0; i < 16; i++) {
    char c = i < (int)s.length() ? s[i] : ' ';
    out[i] = (uint8_t)(c > 126 || c < 32 ? ' ' : c);
  }
}

bool Robot::lcdText(const String &top, const String &bottom) {
  touch();
  uint8_t line[16];

  const uint8_t head1[5] = { 35, 2, 43, 17, 11 };
  if (!send(head1, 5)) return false;
  pad16(top, line);
  if (!send(line, 16)) return false;

  const uint8_t head2[3] = { 43, 17, 12 };
  if (!send(head2, 3)) return false;
  pad16(bottom, line);
  if (!send(line, 16)) return false;

  uint32_t drainUntil = millis() + 400;
  while ((int32_t)(millis() - drainUntil) < 0) {
    if (bt.available()) {
      if (!recvChunk(drainUntil)) return false;
    } else {
      delay(5);
    }
  }

  return writeReg(MOD_MOTHERBOARD, MB_LCD_CONTROL, 17);
}

/* ------------------------------------------------------------------ */
/* file transfer. Paths are relative to /mnt/disk.                     */
/* ------------------------------------------------------------------ */

bool Robot::awaitFileResult(uint32_t deadline, uint8_t &token, uint8_t &status) {
  while (!sawFileResult) {
    if (!recvChunk(deadline)) { fail("no answer to a file command"); return false; }
  }
  token = fileToken;
  status = fileStatus;
  return true;
}

bool Robot::openPath(uint8_t mode, const String &path, uint8_t &token) {
  if (!(grantedCaps & CAP_TRANSFER)) {
    err = "the robot did not grant TRANSFER";
    return false;
  }
  if (path.length() > 255) { err = "path too long"; return false; }
  touch();
  clearFlags();

  uint8_t head[3] = { FILE_OPEN, mode, (uint8_t)path.length() };
  if (!send(head, 3)) return false;
  if (!send((const uint8_t *)path.c_str(), path.length())) return false;

  uint8_t st = 0xFF;
  if (!awaitFileResult(millis() + FILE_TIMEOUT_MS, token, st)) return false;
  if (st != FILE_OK) {
    err = "robot refused to open " + path + " (status " + String(st) + ")";
    return false;
  }
  return true;
}

bool Robot::closeToken(uint8_t token) {
  clearFlags();
  uint8_t pkt[2] = { FILE_CLOSE, token };
  if (!send(pkt, 2)) return false;
  uint8_t t = 0, st = 0xFF;
  return awaitFileResult(millis() + FILE_TIMEOUT_MS, t, st);
}

bool Robot::listDir(const String &relPath, DirEntry *out, int max, int &count) {
  count = 0;
  uint8_t token = 0;
  if (!openPath(FILE_MODE_DIR, relPath, token)) return false;

  for (;;) {
    clearFlags();
    uint8_t pkt[2] = { DIR_NEXT, token };
    if (!send(pkt, 2)) return false;

    uint32_t deadline = millis() + FILE_TIMEOUT_MS;
    while (!sawDirEntry && !sawFileResult) {
      if (!recvChunk(deadline)) { fail("no answer listing " + relPath); return false; }
    }
    if (sawFileResult && !sawDirEntry) break;  /* error ends the walk */
    if (dirFlag == 0) break;                   /* no more entries */

    if (count < max) {
      out[count].type = dirType;
      out[count].name = dirName;
      count++;
    }
    if (count >= max) break;
  }

  closeToken(token);
  return true;
}

bool Robot::readFile(const String &relPath, String &out, uint32_t maxBytes) {
  out = "";

  /* Bluedroid Classic leaves only ~30 kB of heap, and the caller escapes
     whatever comes back into JSON on top of this buffer. Refuse early
     rather than fragmenting the heap into a crash halfway through. */
  uint32_t budget = ESP.getFreeHeap() / 4;
  if (budget < 2048) {
    err = "not enough free memory to read " + relPath;
    return false;
  }
  if (maxBytes > budget) maxBytes = budget;

  uint8_t token = 0;
  if (!openPath(FILE_MODE_READ, relPath, token)) return false;

  out.reserve(maxBytes < 4096 ? maxBytes : 4096);

  const uint16_t want = 512;
  while (out.length() < maxBytes) {
    clearFlags();
    uint8_t pkt[4] = { FILE_GET, token, (uint8_t)(want & 0xFF), (uint8_t)(want >> 8) };
    if (!send(pkt, 4)) return false;

    uint32_t deadline = millis() + FILE_TIMEOUT_MS;
    while (!sawFileData && !sawFileResult) {
      if (!recvChunk(deadline)) { fail("no answer reading " + relPath); return false; }
    }
    if (sawFileResult && !sawFileData) break;
    if (fileChunk.length() == 0) break;  /* end of file */
    out += fileChunk;
    if (fileChunk.length() < want) break;
  }

  closeToken(token);
  return true;
}

bool Robot::streamFile(const String &relPath,
                       std::function<bool(const uint8_t *, size_t)> sink) {
  /* Same conversation as readFile, but each chunk is handed straight to
     the sink and then dropped, so a 30 kB JPEG costs the same heap as a
     512-byte text file. Nothing is escaped, so binary survives. */
  uint8_t token = 0;
  if (!openPath(FILE_MODE_READ, relPath, token)) return false;

  const uint16_t want = 512;
  for (;;) {
    clearFlags();
    uint8_t pkt[4] = { FILE_GET, token, (uint8_t)(want & 0xFF), (uint8_t)(want >> 8) };
    if (!send(pkt, 4)) return false;

    uint32_t deadline = millis() + FILE_TIMEOUT_MS;
    while (!sawFileData && !sawFileResult) {
      if (!recvChunk(deadline)) {
        fail("no answer streaming " + relPath);
        return false;
      }
    }
    if (sawFileResult && !sawFileData) break;

    size_t n = fileChunk.length();
    if (n == 0) break;
    if (!sink((const uint8_t *)fileChunk.c_str(), n)) {
      closeToken(token);
      return true;              /* caller asked to stop; not an error */
    }
    if (n < want) break;        /* short chunk means end of file */
  }

  closeToken(token);
  return true;
}

bool Robot::writeFileTo(const String &relPath, const uint8_t *data, uint32_t len) {
  /* Mode 2 truncates an existing file, so this overwrites. Callers that
     must not clobber anything check for the file first. */
  uint8_t token = 0;
  if (!openPath(FILE_MODE_WRITE, relPath, token)) return false;

  const uint32_t step = 512;
  for (uint32_t off = 0; off < len; off += step) {
    uint32_t n = (len - off < step) ? (len - off) : step;
    clearFlags();
    uint8_t head[4] = { FILE_PUT, token, (uint8_t)(n & 0xFF), (uint8_t)(n >> 8) };
    if (!send(head, 4)) return false;
    if (!send(data + off, n)) return false;

    uint8_t t = 0, st = 0xFF;
    if (!awaitFileResult(millis() + FILE_WRITE_TIMEOUT_MS, t, st)) return false;
    if (st != FILE_OK) {
      err = "write failed at byte " + String(off) + " (status " + String(st) + ")";
      closeToken(token);
      return false;
    }
  }

  return closeToken(token);
}
