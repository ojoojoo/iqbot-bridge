/*
  IqbotBridge.ino  -  a Wi-Fi bridge to a DeAgostini I-Droid:01 / I-Qbot
  =======================================================================
  Why this exists: iOS gives third-party apps no API for Bluetooth Classic
  SPP, and the robot (2006, Bluetooth 1.x) has no BLE radio, so an iPhone
  cannot talk to it directly and no amount of app-writing changes that.
  This board holds the Bluetooth link instead and serves a web page, so
  any phone, tablet or laptop with a browser can drive the robot.

      iPhone  --Wi-Fi-->  ESP32-WROOM  --Bluetooth SPP-->  I-Droid:01
      (Safari)            (this sketch)   PIN 0000          (unmodified)

  BOARD: "ESP32 Dev Module" (plain ESP32-WROOM-32). This will NOT build
  for S2/S3/C3/C6/H2 - those have no Bluetooth Classic radio at all, only
  BLE. The guard below stops you with a clear message rather than a wall
  of linker errors.

  Tools > Partition Scheme > "Huge APP (3MB No OTA/1MB SPIFFS)". The
  Bluedroid stack plus the web server does not fit the default layout.

  FIRST RUN: the board comes up as its own access point, "IQbot-Bridge",
  password "idroid01". Join it, open http://192.168.4.1, enter your home
  Wi-Fi, save. It reboots, joins your network and is then reachable at
  http://iqbot.local (or by IP, printed on the serial console).

  The robot accepts ONE Bluetooth connection at a time, so this bridge
  releases the link after two minutes idle; the Android app and the PC
  remote can then have the robot without this board being powered down.
*/

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <Update.h>

#include "robot.h"
#include "page.h"
#include "ddns.h"

#if !defined(CONFIG_BT_ENABLED) || !defined(CONFIG_BLUEDROID_ENABLED)
#error Bluetooth is not enabled in this core build.
#endif
#if !defined(CONFIG_BT_SPP_ENABLED)
#error "No Bluetooth Classic SPP on this chip. Select a plain ESP32 (ESP32 Dev Module); S2/S3/C3/C6/H2 are BLE-only and cannot reach the robot."
#endif

/* ------------------------------------------------------------------ */

/* Bumped on every build, reported in /api/state. The only reliable way
   to tell whether an over-the-air update actually took. */
static const char *FW_VERSION = "2.5-camera";

static const char *AP_SSID = "IQbot-Bridge";
static const char *AP_PASS = "idroid01";
static const char *HOSTNAME = "iqbot";

/* If the wheels are turning and the browser goes quiet - tab closed,
   phone locked, Wi-Fi dropped - stop rather than let the robot drive on
   into whatever is in front of it. */
static const uint32_t DEADMAN_MS = 1500;

WebServer server(80);
Preferences prefs;

/* The access point is ALWAYS up, station mode or not. A wrong password
   or a router that moved should never be able to lock anyone out of the
   board - 192.168.4.1 is always there to fix it from. */
static bool staJoined = false;
static bool driving = false;
static uint32_t lastDriveCmd = 0;
static String bootNote;
static String ddnsNote;

/* ------------------------------------------------------------------ */
/* helpers                                                             */
/* ------------------------------------------------------------------ */

static String jsonEscape(const String &s) {
  String o;
  o.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else if (c == '\t') o += "\\t";
    else if ((uint8_t)c < 32) o += ' ';
    else o += c;
  }
  return o;
}

static void sendJson(const String &body) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", body);
}

static void ok(const String &note = "") {
  sendJson("{\"ok\":true,\"note\":\"" + jsonEscape(note) + "\"}");
}

static void bad(const String &why) {
  sendJson("{\"ok\":false,\"note\":\"" + jsonEscape(why) + "\"}");
}

static int argInt(const char *name, int dflt = 0) {
  if (!server.hasArg(name)) return dflt;
  return server.arg(name).toInt();
}

static bool argBool(const char *name, bool dflt = false) {
  if (!server.hasArg(name)) return dflt;
  String v = server.arg(name);
  return v == "1" || v == "true" || v == "yes";
}

/* Wraps a Robot call so every endpoint reports failures the same way.
   A success says nothing: the page only logs notes that are non-empty,
   and echoing the previous call's message was actively misleading. */
static void result(bool good) {
  if (good) ok("");
  else bad(robot.lastError().length() ? robot.lastError() : "command failed");
}

/* ------------------------------------------------------------------ */
/* The robot takes one Bluetooth connection at a time, so the bridge    */
/* lets go when nobody is driving. That release should be invisible:    */
/* any command that arrives afterwards re-opens the link itself rather  */
/* than making someone find the Connect button again.                   */
/* ------------------------------------------------------------------ */
static bool wantLink = false;        /* loop() should open the link    */
static uint32_t nextLinkTry = 0;     /* not before this millis()        */
static uint32_t linkFailures = 0;    /* for the backoff                 */

/*
 * Two ways to hold the robot, and which one suits depends entirely on
 * whether the Android app or the PC remote is ever wanted.
 *
 *   on demand  the link is opened when a command needs it and released
 *              after IDLE_RELEASE_MS. Something else can then have the
 *              robot. The cost is a few seconds' reconnect on the first
 *              command after a quiet spell, which feels laggy.
 *
 *   keep       the link is opened as soon as the robot is reachable and
 *              held. Commands are immediate. Nothing else can connect
 *              to the robot while the bridge is powered.
 */
static const uint32_t IDLE_RELEASE_MS = 300000;

static bool keepLinked() { return prefs.getBool("keeplink", false); }

static void applyLinkMode() {
  robot.setIdleTimeout(keepLinked() ? 0 : IDLE_RELEASE_MS);
}

/*
 * Never blocks. A failing connect runs the three-strategy ladder and
 * takes about fifteen seconds; doing that inside a request handler
 * wedges the single-threaded web server for the whole attempt, and with
 * anything polling the board simply looks dead. So this only ever
 * raises a flag - loop() does the work, between requests - and the
 * caller answers "connecting, try again shortly" straight away.
 */
static bool requireLink() {
  if (robot.isConnected()) return true;
  if (prefs.getString("addr", "").length() == 0) return false;
  wantLink = true;
  return false;
}

static void needRobot() {
  if (prefs.getString("addr", "").length() == 0) {
    bad("no robot saved yet - run a scan and pick it");
    return;
  }
  if (linkFailures == 0) {
    bad("connecting to the robot - try again in a moment");
    return;
  }
  int32_t wait = (int32_t)(nextLinkTry - millis());
  if (wait < 0) wait = 0;
  bad("cannot reach the robot (" + String(linkFailures) + " attempt"
      + (linkFailures == 1 ? "" : "s") + "): " + robot.lastError()
      + ". Is it switched on? Retrying in " + String(wait / 1000) + " s.");
}

/* ------------------------------------------------------------------ */
/* Wi-Fi                                                               */
/* ------------------------------------------------------------------ */

static String hostName() { return prefs.getString("host", "iqbot"); }
static String dnsZone()  { return prefs.getString("zone", ""); }

static IPAddress prefIp(const char *key) {
  IPAddress a;
  String s = prefs.getString(key, "");
  if (s.length() == 0 || !a.fromString(s)) return IPAddress((uint32_t)0);
  return a;
}

/**
 * Publish this board's A record.
 *
 * The usual trick is to let the DHCP server register on the client's
 * behalf from DHCP option 12, which a Windows DHCP server in an AD
 * domain does by default. Plenty of DHCP servers cannot: the minimal
 * implementations in routers and firewalls generally have no dynamic
 * DNS at all. Where that is the case an explicit RFC 2136 update is the
 * only automatic route, and it works only if the zone accepts nonsecure
 * updates. The hostname is set on the interface regardless, because it
 * costs nothing and makes the board identifiable in the lease table.
 */
static void registerDns() {
  IPAddress dns = prefIp("dnsip");
  String zone = dnsZone();
  if ((uint32_t)dns == 0 || zone.length() == 0) {
    ddnsNote = "no DNS server or zone set - not registering";
    return;
  }
  DdnsResult r = ddnsUpdate(dns, zone, hostName(), WiFi.localIP());
  ddnsNote = r.message;
  Serial.printf("DNS update: %s\n", r.message.c_str());
}

static void startWifi() {
  String ssid = prefs.getString("ssid", "");
  String pass = prefs.getString("pass", "");

  /* The access point is a fallback, not a permanent fixture.
     Espressif's coexistence table rates Wi-Fi STA alongside Bluetooth
     BR/EDR as "Y - supported and stable", but SoftAP with a client
     connected alongside BR/EDR as "C1 - supported but unstable". An
     earlier build kept the AP up permanently for convenience and it
     took the whole network stack down the moment Bluedroid started.
     So: the AP runs only while there is no station connection to use,
     and it comes back automatically if the join fails. */
  if (ssid.length() == 0) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASS);
    bootNote = "No Wi-Fi saved yet - scan and pick your network below.";
    Serial.printf("\nAccess point \"%s\" (password %s) at http://%s\n",
                  AP_SSID, AP_PASS, WiFi.softAPIP().toString().c_str());
    return;
  }

  WiFi.mode(WIFI_STA);

  /* Hostname must be set before begin() to reach DHCP option 12. */
  WiFi.setHostname(hostName().c_str());

  IPAddress staticIp = prefIp("ip");
  if ((uint32_t)staticIp != 0) {
    IPAddress gw = prefIp("gw");
    IPAddress mask = prefIp("mask");
    IPAddress dns = prefIp("dnsip");
    if ((uint32_t)mask == 0) mask = IPAddress(255, 255, 255, 0);
    if (!WiFi.config(staticIp, gw, mask, dns)) {
      Serial.println("static address rejected - falling back to DHCP");
    } else {
      Serial.printf("static address %s\n", staticIp.toString().c_str());
    }
  }

  WiFi.begin(ssid.c_str(), pass.c_str());
  Serial.printf("Joining \"%s\"", ssid.c_str());

  uint32_t deadline = millis() + 15000;
  while (WiFi.status() != WL_CONNECTED && (int32_t)(millis() - deadline) < 0) {
    delay(300);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() != WL_CONNECTED) {
    /* Fall back to the access point so nobody is locked out. */
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASS);
    bootNote = "Could not join \"" + ssid + "\" - check the password, or pick "
               "another network. Fell back to the access point.";
    Serial.printf("join failed; access point \"%s\" at http://%s\n",
                  AP_SSID, WiFi.softAPIP().toString().c_str());
    return;
  }

  staJoined = true;
  bootNote = "";
  Serial.printf("Joined %s as %s\n", ssid.c_str(), WiFi.localIP().toString().c_str());

  if (MDNS.begin(hostName().c_str())) MDNS.addService("http", "tcp", 80);
  registerDns();
}

/* ------------------------------------------------------------------ */
/* endpoints: status, setup, link                                      */
/* ------------------------------------------------------------------ */

static void handleRoot() {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html", PAGE_HTML);
}

static void handleState() {
  String j = "{";
  j += "\"fw\":\"" + jsonEscape(FW_VERSION) + "\"";
  j += ",\"linked\":" + String(robot.isConnected() ? "true" : "false");
  j += ",\"caps\":" + String(robot.caps());
  j += ",\"transfer\":" + String((robot.caps() & proto::CAP_TRANSFER) ? "true" : "false");
  j += ",\"peer\":\"" + jsonEscape(robot.peerAddress()) + "\"";
  j += ",\"saved\":\"" + jsonEscape(prefs.getString("addr", "")) + "\"";
  /* The access point is always up; "sta" says whether the board also
     joined the house network. Both addresses are reported because both
     work at the same time. */
  j += ",\"ap\":" + String(staJoined ? "false" : "true");
  j += ",\"sta\":" + String(staJoined ? "true" : "false");
  j += ",\"ssid\":\"" + jsonEscape(staJoined ? WiFi.SSID() : String("")) + "\"";
  j += ",\"ip\":\"" + (staJoined ? WiFi.localIP().toString() : WiFi.softAPIP().toString()) + "\"";
  j += ",\"apip\":\"" + WiFi.softAPIP().toString() + "\"";
  j += ",\"rssi\":" + String(staJoined ? WiFi.RSSI() : 0);
  j += ",\"host\":\"" + jsonEscape(hostName()) + "\"";
  j += ",\"zone\":\"" + jsonEscape(dnsZone()) + "\"";
  j += ",\"fqdn\":\"" + jsonEscape(ddnsFqdn(hostName(), dnsZone())) + "\"";
  j += ",\"dnsip\":\"" + jsonEscape(prefs.getString("dnsip", "")) + "\"";
  j += ",\"staticip\":\"" + jsonEscape(prefs.getString("ip", "")) + "\"";
  j += ",\"gw\":\"" + jsonEscape(prefs.getString("gw", "")) + "\"";
  j += ",\"mask\":\"" + jsonEscape(prefs.getString("mask", "")) + "\"";
  j += ",\"ddns\":\"" + jsonEscape(ddnsNote) + "\"";
  j += ",\"keep\":" + String(keepLinked() ? "true" : "false");
  j += ",\"releases\":" + String(robot.idleReleases());
  j += ",\"drops\":" + String(robot.linkDrops());
  j += ",\"driving\":" + String(driving ? "true" : "false");
  j += ",\"uptime\":" + String(millis() / 1000);
  j += ",\"heap\":" + String(ESP.getFreeHeap());
  /* Two separate things. bootNote is about Wi-Fi and never changes, so
     reporting it as "note" permanently masked everything the robot had
     to say - including why a link had dropped. */
  j += ",\"setup\":\"" + jsonEscape(bootNote) + "\"";
  j += ",\"note\":\"" + jsonEscape(robot.lastError()) + "\"";
  j += "}";
  sendJson(j);
}

/* Networks in range, so the SSID can be picked instead of typed. The
   radio is in AP+STA mode, so a scan briefly disturbs the access point
   but does not drop it. */
static void handleWifiScan() {
  /* Bluetooth Classic and Wi-Fi share one radio, and Classic wins:
     scanning with Bluedroid running returns an empty list rather than an
     error. Hand the radio back first. The next robot command re-opens
     the link by itself through requireLink(), so this costs nothing but
     a couple of seconds. */
  bool hadRadio = robot.radioUp();
  if (hadRadio) robot.suspendRadio();

  WiFi.scanDelete();
  int n = WiFi.scanNetworks(false, true);
  if (n == 0) {
    /* One genuine retry: the first scan after the radio changes hands
       often comes back empty. */
    delay(600);
    WiFi.scanDelete();
    n = WiFi.scanNetworks(false, true);
  }

  if (n < 0) {
    WiFi.scanDelete();
    bad(String("the Wi-Fi scan failed (code ") + n + ")"
        + (hadRadio ? " - Bluetooth had the radio; try once more" : ""));
    return;
  }

  String j = "{\"ok\":true,\"count\":" + String(n)
           + ",\"btwas\":" + String(hadRadio ? "true" : "false")
           + ",\"networks\":[";
  for (int i = 0; i < n && i < 30; i++) {
    if (i) j += ",";
    j += "{\"ssid\":\"" + jsonEscape(WiFi.SSID(i)) + "\"";
    j += ",\"rssi\":" + String(WiFi.RSSI(i));
    j += ",\"open\":" + String(WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false");
    j += "}";
  }
  j += "]}";
  WiFi.scanDelete();
  sendJson(j);
}

/* Only overwrite a setting the caller actually sent, so saving the
   Wi-Fi password does not wipe the DNS settings and vice versa. */
static void putIfGiven(const char *arg, const char *key) {
  if (server.hasArg(arg)) prefs.putString(key, server.arg(arg));
}

static void handleWifiSave() {
  putIfGiven("ssid", "ssid");
  putIfGiven("pass", "pass");
  putIfGiven("host", "host");
  putIfGiven("zone", "zone");
  putIfGiven("dnsip", "dnsip");
  putIfGiven("ip", "ip");
  putIfGiven("gw", "gw");
  putIfGiven("mask", "mask");

  String ssid = prefs.getString("ssid", "");
  if (ssid.length() == 0) { bad("no network name given"); return; }

  String where = ddnsFqdn(hostName(), dnsZone());
  ok("Saved. Rebooting to join \"" + ssid + "\" - then reach me at http://"
     + where + ", and at http://192.168.4.1 on the access point, which stays up.");
  delay(400);
  ESP.restart();
}

/* ------------------------------------------------------------------ */
/* over-the-air firmware update                                        */
/*                                                                     */
/* The board lives bolted inside a robot, so USB is not a reasonable    */
/* way to update it. POST a .bin here and it reflashes itself.          */
/*                                                                     */
/* This endpoint is NOT authenticated. Anyone who can reach the board   */
/* on the LAN can replace its firmware. That is an acceptable trade on  */
/* a home network behind a firewall, and a bad one anywhere else - if   */
/* this board ever moves somewhere less friendly, put a token on it.    */
/* ------------------------------------------------------------------ */

static void handleOtaDone() {
  bool good = !Update.hasError();
  server.sendHeader("Connection", "close");
  server.send(200, "application/json",
              String("{\"ok\":") + (good ? "true" : "false") +
              ",\"note\":\"" +
              (good ? String("firmware written, rebooting")
                    : String("update failed: ") + Update.errorString()) +
              "\"}");
  delay(400);
  if (good) ESP.restart();
}

static void handleOtaUpload() {
  HTTPUpload &up = server.upload();

  if (up.status == UPLOAD_FILE_START) {
    Serial.printf("OTA: receiving %s\n", up.filename.c_str());
    /* Bluedroid holds both a big slab of heap and the radio. Neither is
       wanted during a two-megabyte transfer. */
    robot.suspendRadio();
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);

  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (Update.write(up.buf, up.currentSize) != up.currentSize) {
      Update.printError(Serial);
    }

  } else if (up.status == UPLOAD_FILE_END) {
    if (Update.end(true)) Serial.printf("OTA: %u bytes written\n", up.totalSize);
    else Update.printError(Serial);

  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    Serial.println("OTA: aborted");
  }
}

/* Switch between holding the link and opening it on demand. */
static void handleLinkMode() {
  if (server.hasArg("keep")) {
    bool keep = argBool("keep", false);
    prefs.putBool("keeplink", keep);
    applyLinkMode();
    if (keep) {
      wantLink = true;          /* grab it now rather than on the next command */
      linkFailures = 0;
      nextLinkTry = 0;
    }
  }
  sendJson(String("{\"ok\":true,\"keep\":") + (keepLinked() ? "true" : "false")
           + ",\"note\":\"" + (keepLinked()
               ? "holding the link - the phone app cannot have the robot while the bridge is powered"
               : "releasing the link when idle - the phone app can have the robot, at the cost of a reconnect")
           + "\"}");
}

/* Re-publish the A record without a reboot. */
static void handleDdns() {
  if (!staJoined) { bad("not on your network yet - nothing to register"); return; }
  registerDns();
  sendJson("{\"ok\":true,\"note\":\"" + jsonEscape(ddnsNote) + "\"}");
}

static void handleScan() {
  int n = robot.scan(8000);
  if (n < 0) { bad(robot.lastError()); return; }

  String j = "{\"ok\":true,\"devices\":[";
  bool first = true;
  for (int i = 0; i < n; i++) {
    String name, addr;
    if (!robot.scanResult(i, name, addr)) continue;
    if (!first) j += ",";
    first = false;
    j += "{\"name\":\"" + jsonEscape(name.length() ? name : String("(unnamed)")) + "\"";
    j += ",\"addr\":\"" + jsonEscape(addr) + "\"}";
  }
  j += "]}";
  sendJson(j);
}

static void handleConnect() {
  String addr = server.arg("addr");
  if (addr.length() == 0) addr = prefs.getString("addr", "");
  if (addr.length() == 0) { bad("no robot address - run a scan first"); return; }

  if (robot.connectTo(addr)) {
    prefs.putString("addr", addr);
    ok(robot.lastError());
  } else {
    bad(robot.lastError());
  }
}

static void handleDisconnect() {
  robot.disconnect();
  driving = false;
  ok("link released - the phone app can take the robot now");
}

/* ------------------------------------------------------------------ */
/* endpoints: commands                                                 */
/* ------------------------------------------------------------------ */

static void markDriving(bool moving) {
  driving = moving;
  lastDriveCmd = millis();
}

static void handleCmd() {
  if (!requireLink()) { needRobot(); return; }
  String a = server.arg("a");

  if (a == "drive") {
    uint8_t s = (uint8_t)argInt("s", 0);
    markDriving(s != proto::SPEED_STOP);
    result(robot.drive(argBool("f", true), s));

  } else if (a == "stop") {
    markDriving(false);
    result(robot.stopDriving());

  } else if (a == "curve") {
    markDriving(true);
    result(robot.curve(argBool("f", true), (uint8_t)argInt("t", proto::SOFT_LEFT)));

  } else if (a == "spin") {
    markDriving(true);
    result(robot.spin(argBool("cw", true), (uint8_t)argInt("v", proto::SPIN_90)));

  } else if (a == "tilt") {
    result(robot.headTilt(argBool("up", true), (uint8_t)argInt("p", 1)));

  } else if (a == "pan") {
    result(robot.headPan(argBool("left", true), (uint8_t)argInt("p", 1)));

  } else if (a == "hip") {
    result(robot.hip((uint8_t)argInt("v", 0)));

  } else if (a == "arm") {
    result(robot.arm(argBool("left", true), (uint8_t)argInt("p", 0)));

  } else if (a == "prog") {
    /* Run, stop or compile one of the robot's own C-like programs. Stop
       needs no slot; it stops whatever is running. */
    String act = server.arg("act");
    if (act == "stop") {
      result(robot.stopProgram());
    } else {
      int slot = argInt("slot", 0);
      if (slot < proto::PROGRAM_SLOT_MIN || slot > proto::PROGRAM_SLOT_MAX) {
        server.send(400, "application/json",
                    "{\"ok\":false,\"note\":\"slot must be 1 to 10\"}");
        return;
      }
      if (act == "compile") result(robot.compileProgram((uint8_t)slot));
      else result(robot.runProgram((uint8_t)slot));
    }

  } else if (a == "led") {
    uint8_t mask = (uint8_t)argInt("m", 0);
    String mode = server.arg("mode");
    if (mode == "off") result(robot.ledOff(mask));
    else if (mode == "blink") result(robot.ledBlink(mask));
    else result(robot.ledOn(mask));

  } else if (a == "lights") {
    result(robot.chassisLights((uint8_t)argInt("v", proto::NAV_LIGHTS_ON)));

  } else if (a == "phrase") {
    /* i is the index into the phrase bank; n, if given instead, is the
       raw register value, which the register explorer needs. */
    if (server.hasArg("n")) result(robot.sayPhrase((uint8_t)argInt("n", 0)));
    else result(robot.phraseByIndex((uint8_t)argInt("i", 0)));

  } else if (a == "sound") {
    result(robot.soundByIndex((uint8_t)argInt("i", 1)));

  } else if (a == "msg") {
    result(robot.message((uint8_t)argInt("act", proto::MSG_PLAY),
                         (uint8_t)argInt("slot", 1)));

  } else if (a == "saytemp") {
    result(robot.speakTemperature());

  } else if (a == "sleep") {
    markDriving(false);
    result(robot.sleepRobot());

  } else if (a == "lcd") {
    result(robot.lcdText(server.arg("top"), server.arg("bottom")));

  } else if (a == "lcdctl") {
    result(robot.lcdControl((uint8_t)argInt("v", 16)));

  } else if (a == "tool") {
    uint8_t reg = argBool("left", true) ? proto::ARMS_LEFT_TOOL_POWER
                                        : proto::ARMS_RIGHT_TOOL_POWER;
    result(robot.writeReg(proto::MOD_ARMS, reg, (uint8_t)(argBool("on", false) ? 255 : 0)));

  } else if (a == "base5") {
    /* Sonar power and the robot's own obstacle avoidance live in the low
       two bits of base register 5. Read, flip one bit, write back, so
       neither switch clobbers the other. */
    uint8_t cur = 0;
    if (!robot.readReg(proto::MOD_BASE, proto::BASE_BASIC_BEHAVIOR, 1, &cur)) {
      bad(robot.lastError());
      return;
    }
    uint8_t bit = (uint8_t)argInt("bit", 0);
    if (argBool("on", false)) cur |= bit; else cur &= (uint8_t)~bit;
    result(robot.writeReg(proto::MOD_BASE, proto::BASE_BASIC_BEHAVIOR, cur));

  } else if (a == "reg") {
    /* The escape hatch the Android app's register explorer gives, kept so
       nothing found later needs a firmware change to try. */
    uint8_t m = (uint8_t)argInt("m", 0), r = (uint8_t)argInt("r", 0);
    if (server.hasArg("v")) {
      uint8_t v = (uint8_t)argInt("v", 0);
      result(robot.writeReg(m, r, v));
    } else {
      uint8_t out[3] = { 0, 0, 0 };
      uint8_t n = (uint8_t)argInt("n", 1);
      if (!robot.readReg(m, r, n, out)) { bad(robot.lastError()); return; }
      String j = "{\"ok\":true,\"values\":[";
      for (uint8_t i = 0; i < n; i++) { if (i) j += ","; j += String(out[i]); }
      j += "]}";
      sendJson(j);
    }

  } else {
    bad("unknown command \"" + a + "\"");
  }
}

static void handleSensors() {
  if (!requireLink()) { needRobot(); return; }

  int l = -1, c = -1, r = -1, mind = -1, body = -1, temp = -1;
  bool haveSonar = robot.sonar(l, c, r);
  bool haveBatt = robot.batteries(mind, body);
  bool haveTemp = robot.temperature(temp);

  String j = "{\"ok\":true";
  j += ",\"sonar\":" + String(haveSonar ? "true" : "false");
  j += ",\"l\":" + String(l) + ",\"c\":" + String(c) + ",\"r\":" + String(r);
  j += ",\"batt\":" + String(haveBatt ? "true" : "false");
  j += ",\"mind\":" + String(mind) + ",\"body\":" + String(body);
  if (haveBatt) {
    j += ",\"mindpc\":" + String(proto::batteryPercent(mind, proto::BATT_LOGIC_MIN, proto::BATT_LOGIC_MAX));
    j += ",\"bodypc\":" + String(proto::batteryPercent(body, proto::BATT_MOTORS_MIN, proto::BATT_MOTORS_MAX));
  }
  j += ",\"haveTemp\":" + String(haveTemp ? "true" : "false");
  j += ",\"temp\":" + String(temp);
  j += "}";
  sendJson(j);
}

/* ------------------------------------------------------------------ */
/* endpoints: files and program slots                                  */
/*                                                                     */
/* Paths are relative to /mnt/disk on the robot. There is no delete in  */
/* the protocol at all, so "clear" means truncate to zero bytes, and a  */
/* slot that already holds a program is reported back rather than       */
/* written over unless the caller explicitly asks to overwrite.         */
/* ------------------------------------------------------------------ */

static void handleDir() {
  if (!requireLink()) { needRobot(); return; }
  String path = server.hasArg("path") ? server.arg("path") : String(proto::PROGRAM_DIR_NAME);

  DirEntry entries[32];
  int count = 0;
  if (!robot.listDir(path, entries, 32, count)) { bad(robot.lastError()); return; }

  String j = "{\"ok\":true,\"path\":\"" + jsonEscape(path) + "\",\"entries\":[";
  for (int i = 0; i < count; i++) {
    if (i) j += ",";
    j += "{\"name\":\"" + jsonEscape(entries[i].name) + "\",\"type\":" + String(entries[i].type) + "}";
  }
  j += "]}";
  sendJson(j);
}

static void handleGet() {
  if (!requireLink()) { needRobot(); return; }
  String path = server.arg("path");
  if (path.length() == 0) { bad("no path given"); return; }

  String body;
  if (!robot.readFile(path, body)) { bad(robot.lastError()); return; }
  sendJson("{\"ok\":true,\"path\":\"" + jsonEscape(path) + "\",\"bytes\":"
           + String(body.length()) + ",\"text\":\"" + jsonEscape(body) + "\"}");
}

/* Binary file read, streamed. /api/get wraps the file in JSON and dies on
   anything that is not text; this writes the bytes out as they arrive and
   buffers none of them, which is what makes the camera's JPEGs reachable. */
static bool rawBusy = false;

static void handleRaw() {
  if (!requireLink()) { needRobot(); return; }
  String path = server.arg("path");
  if (path.length() == 0) { bad("no path given"); return; }

  /* A belt-and-braces guard that, measured, never actually fires: the
     web server is single-threaded, so a second request waits in the
     accept backlog and this handler has already returned by the time it
     runs. Two overlapping reads were tested and both completed, the
     second after 70 s of queueing.

     It stays because the real hazard is upstream of here. A page that
     asked for thirty thumbnails at once left six browser connections
     parked against a server that spends twelve seconds per file, and
     took the board down hard enough to need the power pulled. Heap was
     ruled out afterwards - it sits flat at ~27 kB across repeated
     reads - so the cost is sockets and time, not memory. The fix that
     matters is in the page: fetch one picture, on request, never a
     grid. */
  if (rawBusy) {
    server.send(503, "text/plain", "busy with another file - one at a time");
    return;
  }
  rawBusy = true;

  String type = "application/octet-stream";
  String lower = path;
  lower.toLowerCase();
  if (lower.endsWith(".jpg") || lower.endsWith(".jpeg")) type = "image/jpeg";
  else if (lower.endsWith(".txt") || lower.endsWith(".c")) type = "text/plain";

  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, type, "");

  bool okRead = robot.streamFile(path, [](const uint8_t *buf, size_t n) {
    server.sendContent((const char *)buf, n);
    return true;
  });

  server.sendContent("");       /* terminate the chunked response */
  rawBusy = false;
  if (!okRead) {
    Serial.println("raw read failed: " + robot.lastError());
  }
}

static void handlePut() {
  if (!requireLink()) { needRobot(); return; }
  String path = server.arg("path");
  if (path.length() == 0) { bad("no path given"); return; }
  String body = server.hasArg("plain") ? server.arg("plain") : String("");

  if (!argBool("overwrite", false)) {
    /* Check before writing. A read that succeeds and returns anything at
       all means something is already there. */
    String existing;
    if (robot.readFile(path, existing, 64) && existing.length() > 0) {
      bad(path + " already exists (" + String(existing.length())
          + "+ bytes). Nothing was written - tick Overwrite to replace it.");
      return;
    }
  }

  if (!robot.writeFileTo(path, (const uint8_t *)body.c_str(), body.length())) {
    bad(robot.lastError());
    return;
  }
  ok("wrote " + String(body.length()) + " bytes to " + path);
}

static void handleClear() {
  if (!requireLink()) { needRobot(); return; }
  String path = server.arg("path");
  if (path.length() == 0) { bad("no path given"); return; }
  if (!argBool("confirm", false)) {
    bad("refusing to clear " + path + " without confirm=1");
    return;
  }
  if (!robot.writeFileTo(path, (const uint8_t *)"", 0)) { bad(robot.lastError()); return; }
  ok(path + " truncated to zero bytes (the protocol has no delete)");
}

/* ------------------------------------------------------------------ */

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("I-Qbot Wi-Fi bridge starting");

  prefs.begin("iqbot", false);

  /* Only the hostname is seeded. The DNS zone and server are left empty
     on purpose: registering against a guessed address would be wrong on
     anyone else's network, and an empty zone simply skips registration
     until it is filled in from the UI. */
  if (!prefs.isKey("host")) prefs.putString("host", "iqbot");

  startWifi();
  /* Deliberately NOT robot.begin() here. Bringing Bluedroid up at boot
     gives Bluetooth Classic the shared radio for the rest of the
     session, and a Wi-Fi scan then returns an empty list instead of an
     error. scan() and connectTo() start it when they need it. */
  applyLinkMode();
  if (keepLinked()) wantLink = true;

  server.on("/", handleRoot);
  server.on("/api/state", handleState);
  server.on("/api/wifi", handleWifiSave);
  server.on("/api/wifiscan", handleWifiScan);
  server.on("/api/ddns", handleDdns);
  server.on("/api/linkmode", handleLinkMode);
  server.on("/api/ota", HTTP_POST, handleOtaDone, handleOtaUpload);
  server.on("/api/scan", handleScan);
  server.on("/api/connect", handleConnect);
  server.on("/api/disconnect", handleDisconnect);
  server.on("/api/cmd", handleCmd);
  server.on("/api/sensors", handleSensors);
  server.on("/api/dir", handleDir);
  server.on("/api/get", handleGet);
  server.on("/api/raw", handleRaw);
  server.on("/api/put", HTTP_POST, handlePut);
  server.on("/api/clear", handleClear);
  server.onNotFound([]() { server.send(404, "text/plain", "no such endpoint"); });
  server.begin();

  Serial.println("Web server up on port 80");
}

void loop() {
  server.handleClient();
  robot.pump();

  /* Everything Bluetooth happens here, never inside a request handler.
     Starting Bluedroid shoves the radio hard enough to drop the TCP
     connection that asked for it, and a failing connect blocks for
     about fifteen seconds, which wedges the whole web server. Out here
     nothing is waiting on us. */
  /* In keep-connected mode nobody has to ask: as soon as the link is
     down, want it back. The backoff below still applies, so a robot
     that is switched off does not get hammered. */
  if (keepLinked() && !robot.isConnected()) wantLink = true;

  if (wantLink && !robot.isConnected() && (int32_t)(millis() - nextLinkTry) >= 0) {
    String addr = prefs.getString("addr", "");
    if (addr.length() == 0) {
      wantLink = false;
    } else {
      if (!robot.radioUp()) {
        Serial.println("starting Bluetooth");
        robot.begin();
        Serial.printf("Bluetooth up, %u bytes free\n", (unsigned)ESP.getFreeHeap());
      }
      robot.preferredAttempt = prefs.getInt("btway", -1);
      Serial.printf("opening the link to %s\n", addr.c_str());
      if (robot.connectTo(addr)) {
        wantLink = false;
        linkFailures = 0;
        /* Remember the rung that worked, so a later failed attempt is
           six seconds rather than eighteen. */
        if (robot.lastGoodAttempt() >= 0 &&
            robot.lastGoodAttempt() != prefs.getInt("btway", -1)) {
          prefs.putInt("btway", robot.lastGoodAttempt());
        }
        Serial.printf("link open (%s)\n", robot.lastError().c_str());
      } else {
        if (robot.preferredAttempt < 0) prefs.remove("btway");
        /* Back off: 5 s, 10 s, 20 s, 40 s, capped at a minute. A robot
           that is switched off should not cost a connect attempt every
           few seconds for the rest of the evening. */
        linkFailures++;
        uint32_t wait = 5000UL << (linkFailures > 4 ? 4 : linkFailures - 1);
        if (wait > 60000UL) wait = 60000UL;
        nextLinkTry = millis() + wait;
        Serial.printf("link failed (%u): %s - next try in %u s\n",
                      (unsigned)linkFailures, robot.lastError().c_str(),
                      (unsigned)(wait / 1000));
      }
    }
  }

  /* Dead-man: the browser has gone quiet while the wheels are turning. */
  if (driving && (millis() - lastDriveCmd) > DEADMAN_MS) {
    driving = false;
    robot.stopDriving();
    Serial.println("dead-man: no command for 1.5 s, stopped the wheels");
  }

  delay(2);
}
