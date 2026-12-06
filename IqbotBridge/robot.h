/*
  robot.h  -  I-Droid:01 / I-Qbot wire protocol for the ESP32 bridge
  ===================================================================
  A port of nl.iqbot.control.{Proto,ChunkWriter,ChunkReader,IqbotClient}
  from the Android app, which was itself reconstructed from
  dea.robot.midlet.jar 1.5.11 (RoboTech srl, 2006) and cross-checked
  against pcremote.jar.

  Byte layouts are unchanged from the Android app, deliberately: the two
  clients must stay interchangeable.

  The protocol carries no length prefix, sync byte or checksum, so one
  lost byte desynchronises the stream permanently. The only recovery is
  to drop the link and reconnect - see Robot::fail().

  Everything here is strict request/response, and every caller is an HTTP
  handler on the single application thread, so the implementation blocks
  with a deadline rather than running a reader task. Unsolicited PING
  from the robot is answered inside the wait loops.
*/

#pragma once

#include <Arduino.h>
#include <BluetoothSerial.h>
#include <functional>

namespace proto {

/* ---- chunk ids ---- */
const uint8_t PING = 1, PONG = 2, SETUP = 3, DISCONNECT = 4;
const uint8_t VIDEO_CONFIG = 10, VIDEO_START = 11, VIDEO_STOP = 12, VIDEO_BLOCK = 13;
const uint8_t INTERNAL_WRITE3 = 17, INTERNAL_WRITE2 = 18, INTERNAL_WRITE1 = 19;
const uint8_t INTERNAL_WRITEERR = 20, INTERNAL_WRITEOK = 21;
const uint8_t INTERNAL_READ3 = 27, INTERNAL_READ2 = 28, INTERNAL_READ1 = 29;
const uint8_t INTERNAL_READERR = 30;
const uint8_t INTERNAL_DATA1 = 31, INTERNAL_DATA2 = 32, INTERNAL_DATA3 = 33;
/* FILE_PUT and FILE_GET are chunks 43 and 44, called FILE_WRITE and
   FILE_READ everywhere else in this project. They are renamed here only
   because the ESP32 core's FS.h - dragged in by WebServer.h - defines
   FILE_READ and FILE_WRITE as macros expanding to "r" and "w", which
   would eat the declarations. */
const uint8_t FILE_OPEN = 40, FILE_CLOSE = 41, FILE_RESULT = 42, FILE_PUT = 43;
const uint8_t FILE_GET = 44, FILE_DATA = 45, DIR_NEXT = 46, DIR_ENTRY = 47;

/* ---- capability bits ---- */
const uint8_t CAP_INTERNAL = 1, CAP_BUS = 2, CAP_AUDIO = 4, CAP_VIDEO = 8;
const uint8_t CAP_MESSAGE = 16, CAP_DEBUG = 32, CAP_TRANSFER = 64, CAP_EXTENSION = 128;

/* ---- modules. VOICE and MOTHERBOARD genuinely share module 3 and
       partition the register space (voice 1-6,9,15 / mb 7-8,10-14). ---- */
const uint8_t MOD_HEAD = 1, MOD_BASE = 2, MOD_VOICE = 3, MOD_MOTHERBOARD = 3, MOD_ARMS = 4;

/* ---- brain and vision, module 0.

   These registers are the only ones that never appear on the I2C bus
   between the modules: the protocol notes say they are reachable solely
   through the Bluetooth link's internal capability, which is the one
   path this bridge already uses for every register, so they need no
   special handling here.

   BR_USER_PROGRAM is what the "Start" button in the PC editor and the
   "User Program -> Start Px" entry on the robot's own LCD menu both end
   up writing. It is write-only, so nothing can be read back to discover
   whether a program is running.                                     ---- */
const uint8_t MOD_BRAIN = 0;
const uint8_t BR_BASIC_BEHAVIOR = 1, BR_USER_PROGRAM = 2, BR_COMMAND = 3;
const uint8_t BR_UP_INDEX = 4, BR_PICTURE = 5, BR_VERSION = 6, BR_SLEEP = 10;

/* values for BR_USER_PROGRAM */
const uint8_t UP_STOP = 0, UP_START = 1, UP_COMPILE = 2;

/* The robot keeps ten program slots; the LCD menu runs P1 to P10. */
const uint8_t PROGRAM_SLOT_MIN = 1, PROGRAM_SLOT_MAX = 10;

/* ---- head ---- */
const uint8_t HEAD_TILT_UP = 1, HEAD_TILT_DOWN = 2, HEAD_PAN_RIGHT = 3, HEAD_PAN_LEFT = 4;
const uint8_t HEAD_LED_ON = 5, HEAD_LED_OFF = 6, HEAD_LED_BLINK = 7;
const uint8_t HEAD_BASIC_BEHAVIOR = 8, HEAD_SOUND_TOUCH = 9, HEAD_SLEEP = 10;
const uint8_t HEAD_PAN_MAX = 12, HEAD_TILT_MAX = 4;
const uint8_t HEAD_POWER_STANDBY = 255, HEAD_POWER_RESET = 85;

/* eye / ear LED mask bits */
const uint8_t LED_LEFT_EAR = 1, LED_LEFT_EYE_YELLOW = 2, LED_LEFT_EYE_RED = 4;
const uint8_t LED_LEFT_EYE_GREEN = 8, LED_RIGHT_EAR = 16, LED_RIGHT_EYE_YELLOW = 32;
const uint8_t LED_RIGHT_EYE_RED = 64, LED_RIGHT_EYE_GREEN = 128;

/* ---- base ---- */
const uint8_t BASE_FORWARD = 1, BASE_BACKWARD = 2, BASE_ROTATE_FWD_CW = 3;
const uint8_t BASE_ROTATE_BWD_CCW = 4, BASE_BASIC_BEHAVIOR = 5;
const uint8_t BASE_ULTRASOUND1 = 6, BASE_ULTRASOUND2 = 7, BASE_ULTRASOUND3 = 8;
const uint8_t BASE_HIP = 9;

const uint8_t SPEED_STOP = 0, SPEED_SLOW = 1, SPEED_FAST = 2;
const uint8_t SPIN = 16, SPIN_45 = 17, SPIN_90 = 18, SPIN_135 = 19, SPIN_180 = 20;
const uint8_t SOFT_LEFT = 32, SOFT_RIGHT = 33, HARD_LEFT = 64, HARD_RIGHT = 65;

/* base register 5 bit flags, as used by the Android app's sonar section */
const uint8_t AVOIDANCE_BIT = 1, SONAR_POWER_BIT = 2;

/* ---- arms ---- */
const uint8_t ARMS_LEFT = 1, ARMS_RIGHT = 2, ARMS_LIGHTS = 3, ARMS_TEMPERATURE = 4;
const uint8_t ARMS_DIGITAL_INOUT = 5, ARMS_DIGITAL_DIR = 6;
const uint8_t ARMS_ANALOG_IN1 = 7, ARMS_ANALOG_IN2 = 8;
const uint8_t ARMS_LEFT_TOOL = 9, ARMS_RIGHT_TOOL = 10;
const uint8_t ARMS_LEFT_TOOL_POWER = 11, ARMS_RIGHT_TOOL_POWER = 12;
const uint8_t NAV_LIGHTS_ON = 1, NAV_LIGHTS_OFF = 2;

/* ---- voice ---- */
const uint8_t VOICE_PHRASE = 1, VOICE_TEMPERATURE = 2, VOICE_MESSAGE = 3;
const uint8_t VOICE_WORDSET = 4, VOICE_COMMAND = 5, VOICE_SNDEXTRA = 6;
const uint8_t VOICE_BASIC_BEHAVIOR = 9, VOICE_PARAMETER = 15;
const uint8_t MSG_STOP = 0, MSG_DELETE = 32, MSG_RECORD = 64, MSG_PLAY = 128;
const uint8_t MSG_MASK = 31, MAX_MESSAGE = 2;

/* Register 3/1 is one id space for both banks: a phrase is its index in
   the app's PHRASES list + 66, a sound its index in SOUNDS + 206. The
   two ranges touch - 141 phrases run 66..206 and sounds start at 206 -
   so value 206 is ambiguous in this reconstruction. It never bites in
   practice because sound index 0 is the "Select a Sound" placeholder and
   is never sent, but it does mean one of the two bases is off by one. */
const uint8_t PHRASE_BASE = 66, SOUND_BASE = 206;

/* ---- motherboard ---- */
const uint8_t MB_BATTERY_MIND = 7, MB_BATTERY_BODY = 8, MB_POWER_MODE = 10;
const uint8_t MB_LCD_LINE1 = 11, MB_LCD_LINE2 = 12, MB_LCD_CONTROL = 13, MB_KEYBOARD = 14;

const uint8_t BATT_LOGIC_MAX = 170, BATT_LOGIC_GOOD = 160;
const uint8_t BATT_LOGIC_LOW = 150, BATT_LOGIC_MIN = 140;
const uint8_t BATT_MOTORS_MAX = 165, BATT_MOTORS_GOOD = 150;
const uint8_t BATT_MOTORS_LOW = 135, BATT_MOTORS_MIN = 115;

/* ---- file transfer. Paths are relative to /mnt/disk. ---- */
const uint8_t FILE_MODE_READ = 1, FILE_MODE_WRITE = 2, FILE_MODE_DIR = 16;
const uint8_t FILE_OK = 0;

/* Where the robot keeps its C-like programs, and how the slots are named. */
const char *const PROGRAM_DIR_NAME = "programs";
inline String programPath(int slot) {
  return String(PROGRAM_DIR_NAME) + "/program" + String(slot) + ".c";
}

/** regaddr = ((module & 7) << 5) | (reg & 31) */
inline uint8_t regaddr(uint8_t module, uint8_t reg) {
  return ((module & 7) << 5) | (reg & 31);
}

inline int batteryPercent(int raw, int lo, int hi) {
  if (hi <= lo) return 0;
  int p = (raw - lo) * 100 / (hi - lo);
  return p < 0 ? 0 : (p > 100 ? 100 : p);
}

}  // namespace proto

/* The constants are namespaced so they can be read as proto::MOD_BASE in
   the sketch, but the class below uses them unqualified throughout. */
using namespace proto;

/* ------------------------------------------------------------------ */
/* One directory entry, as DIR_ENTRY delivers it.                      */
/* ------------------------------------------------------------------ */
struct DirEntry {
  uint8_t type;
  String name;
};

/* ------------------------------------------------------------------ */
/* The robot link.                                                     */
/*                                                                     */
/* Call pump() from loop() so PING is answered and the idle timer can  */
/* drop the link. Every command returns false on timeout or protocol   */
/* error and leaves lastError() set.                                   */
/* ------------------------------------------------------------------ */
class Robot {
 public:
  /* The Android app asks for INTERNAL|VIDEO|TRANSFER (0x49). We add BUS
     on top (0x4B): the ultrasound registers 2/6..2/8 read a flat zero
     through INTERNAL alone, in this client and in the Android one, and
     sampling may sit behind the bus capability. The robot answers SETUP
     with what it actually granted, so asking costs nothing if it says no.
     Video frames are never requested, only the capability, because a
     VIDEO_BLOCK we did not expect would desynchronise the stream. */
  static const uint8_t WANT_CAPS = CAP_INTERNAL | CAP_BUS | CAP_VIDEO | CAP_TRANSFER;
  static const uint32_t LINK_SPEED = 230400;

  static const uint32_t HANDSHAKE_TIMEOUT_MS = 8000;
  static const uint32_t REG_TIMEOUT_MS = 3000;
  static const uint32_t FILE_TIMEOUT_MS = 8000;
  static const uint32_t FILE_WRITE_TIMEOUT_MS = 20000;

  /* Bringing Bluedroid up is deliberately lazy: scan() and connectTo()
     call this themselves. Nothing else should, because Bluetooth
     Classic and Wi-Fi share one radio and Classic wins almost every
     arbitration - a Wi-Fi scan with Bluedroid running comes back empty
     rather than failing, which is a miserable thing to debug. */
  void begin();

  /* Hand the radio back to Wi-Fi. The link is dropped; the next robot
     command brings both back up through requireLink(). */
  void suspendRadio();
  bool radioUp() const { return started; }

  /* Bluetooth discovery, so the robot can be picked from a list rather
     than having its address typed in. */
  int  scan(uint32_t ms);
  bool scanResult(int i, String &name, String &addr);

  /* addr is "11:22:33:44:55:66". Pairs with legacy PIN, sends SETUP and
     waits for the robot's answer. */
  bool connectTo(const String &addr);

  /* Which of the three connect strategies to try. -1 means "walk the
     whole ladder", which costs about eighteen seconds when the robot is
     switched off. Set it to the index that last worked and a failed
     attempt costs a third of that. A preferred attempt that fails is
     cleared, so the next try walks the ladder again and the thing heals
     itself if the robot's Bluetooth stack ever behaves differently. */
  int preferredAttempt = -1;
  int lastGoodAttempt() const { return lastGood; }
  void disconnect();
  bool isConnected() const { return linked; }
  uint8_t caps() const { return grantedCaps; }

  /* Answers PING, and drops an idle link so the phone app can take over. */
  void pump();

  /* 0 disables the idle release, which is what "keep connected" mode
     wants: the link is then held until the robot or the radio drops it. */
  void setIdleTimeout(uint32_t ms) { idleMs = ms; }
  uint32_t idleTimeout() const { return idleMs; }
  void touch() { lastUse = millis(); }

  /* Told apart deliberately. A link we let go of on purpose and a link
     that fell over feel identical from the outside, and the difference
     decides whether "it keeps disconnecting" is a setting or a fault. */
  uint32_t idleReleases() const { return releases; }
  uint32_t linkDrops() const { return drops; }

  const String &lastError() const { return err; }
  const String &peerAddress() const { return peer; }

  /* ---- registers ---- */
  bool writeReg(uint8_t module, uint8_t reg, const uint8_t *vals, uint8_t n);
  bool writeReg(uint8_t module, uint8_t reg, uint8_t val) { return writeReg(module, reg, &val, 1); }
  bool readReg(uint8_t module, uint8_t reg, uint8_t n, uint8_t *out);

  /* ---- motion and body ---- */
  bool drive(bool forward, uint8_t speed);
  bool stopDriving() { return writeReg(MOD_BASE, BASE_FORWARD, SPEED_STOP); }
  bool curve(bool forward, uint8_t turn);
  bool spin(bool clockwise, uint8_t amount);
  bool headTilt(bool up, uint8_t pos);
  bool headPan(bool left, uint8_t pos);
  bool hip(uint8_t v) { return writeReg(MOD_BASE, BASE_HIP, v); }

  /* ---- user programs.

     Selecting the slot and acting on it are two separate writes, and the
     robot keeps the index until something changes it, so the two are
     always sent together here: a run that silently used whatever index
     happened to be left over would start the wrong program. Only one
     program runs at a time, and an uncompiled one will not start. */
  bool programIndex(uint8_t slot) { return writeReg(MOD_BRAIN, BR_UP_INDEX, slot); }
  bool programCommand(uint8_t c) { return writeReg(MOD_BRAIN, BR_USER_PROGRAM, c); }
  bool runProgram(uint8_t slot) { return programIndex(slot) && programCommand(UP_START); }
  bool compileProgram(uint8_t slot) { return programIndex(slot) && programCommand(UP_COMPILE); }
  bool stopProgram() { return programCommand(UP_STOP); }
  bool selectedProgram(uint8_t &slot) { return readReg(MOD_BRAIN, BR_UP_INDEX, 1, &slot); }
  bool arm(bool left, uint8_t pos) { return writeReg(MOD_ARMS, left ? ARMS_LEFT : ARMS_RIGHT, pos); }

  /* ---- lights, voice ---- */
  bool ledOn(uint8_t mask) { return writeReg(MOD_HEAD, HEAD_LED_ON, mask); }
  bool ledOff(uint8_t mask) { return writeReg(MOD_HEAD, HEAD_LED_OFF, mask); }
  bool ledBlink(uint8_t mask) { return writeReg(MOD_HEAD, HEAD_LED_BLINK, mask); }
  bool chassisLights(uint8_t v) { return writeReg(MOD_ARMS, ARMS_LIGHTS, v); }
  /* Raw register 3/1 value. Both banks go through here - see the note on
     PHRASE_BASE above - so prefer the two index helpers below. */
  bool sayPhrase(uint8_t registerValue) { return writeReg(MOD_VOICE, VOICE_PHRASE, registerValue); }
  bool phraseByIndex(uint8_t i) { return sayPhrase((uint8_t)(PHRASE_BASE + i)); }
  bool soundByIndex(uint8_t i) { return sayPhrase((uint8_t)(SOUND_BASE + i)); }
  bool message(uint8_t action, uint8_t slot);
  bool speakTemperature();
  bool sleepRobot() { return writeReg(MOD_HEAD, HEAD_SLEEP, HEAD_POWER_STANDBY); }

  /* ---- readings ---- */
  bool batteries(int &mind, int &body);
  bool temperature(int &celsius);
  bool sonar(int &l, int &c, int &r);

  /* ---- chest display. Not a register write: a fixed byte run, then
         register 3/13 = 17 to show it. ---- */
  bool lcdText(const String &top, const String &bottom);
  bool lcdControl(uint8_t v) { return writeReg(MOD_MOTHERBOARD, MB_LCD_CONTROL, v); }

  /* ---- files, relative to /mnt/disk ---- */
  bool listDir(const String &relPath, DirEntry *out, int max, int &count);
  bool readFile(const String &relPath, String &out, uint32_t maxBytes = 65535);

  /* Binary-safe read. readFile above accumulates the whole file into a
     String and the caller JSON-escapes it, which rules out anything with
     a NUL or a high byte in it, and the heap budget rules out anything
     bigger than a few kB anyway. A JPEG from the robot's camera is both.
     This hands each chunk straight to the sink as it arrives and keeps
     nothing, so file size stops mattering. Return false from the sink to
     stop early. */
  bool streamFile(const String &relPath,
                  std::function<bool(const uint8_t *, size_t)> sink);
  bool writeFileTo(const String &relPath, const uint8_t *data, uint32_t len);

 private:
  BluetoothSerial bt;
  bool linked = false;
  bool started = false;
  uint8_t grantedCaps = 0;
  uint32_t grantedSpeed = 0;
  String err;
  String peer;
  uint32_t lastUse = 0;
  uint32_t idleMs = 120000;
  int lastGood = -1;
  uint32_t releases = 0;
  uint32_t drops = 0;

  /* Set by the chunk parser for whichever reply is being waited on. */
  uint8_t  regData[3];
  uint8_t  regCount = 0;
  bool     sawWriteOk = false, sawWriteErr = false, sawReadErr = false;
  bool     sawSetup = false;
  bool     sawFileResult = false;
  uint8_t  fileToken = 0, fileStatus = 0xFF;
  bool     sawFileData = false;
  String   fileChunk;
  bool     sawDirEntry = false;
  uint8_t  dirFlag = 0, dirType = 0;
  String   dirName;

  void fail(const String &why);
  bool send(const uint8_t *b, size_t n);
  int  readByte(uint32_t deadline);
  bool readExact(uint8_t *dst, size_t n, uint32_t deadline);
  bool recvChunk(uint32_t deadline);
  void clearFlags();

  bool openPath(uint8_t mode, const String &path, uint8_t &token);
  bool closeToken(uint8_t token);
  bool awaitFileResult(uint32_t deadline, uint8_t &token, uint8_t &status);
};

extern Robot robot;
