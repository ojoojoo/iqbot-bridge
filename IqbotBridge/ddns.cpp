/*
  ddns.cpp  -  RFC 2136 DNS UPDATE over UDP
*/

#include "ddns.h"
#include <WiFiUdp.h>

/* ------------------------------------------------------------------ */
/* message building                                                    */
/* ------------------------------------------------------------------ */

static void put16(uint8_t *b, size_t &n, uint16_t v) {
  b[n++] = (uint8_t)(v >> 8);
  b[n++] = (uint8_t)(v & 0xFF);
}

static void put32(uint8_t *b, size_t &n, uint32_t v) {
  b[n++] = (uint8_t)(v >> 24);
  b[n++] = (uint8_t)(v >> 16);
  b[n++] = (uint8_t)(v >> 8);
  b[n++] = (uint8_t)(v & 0xFF);
}

/* A name as length-prefixed labels, terminated by a zero byte. No
   compression pointers: the messages here are tiny and every server
   accepts the uncompressed form. */
static bool putName(uint8_t *b, size_t &n, size_t cap, const String &name) {
  int start = 0;
  while (start < (int)name.length()) {
    int dot = name.indexOf('.', start);
    if (dot < 0) dot = name.length();
    int len = dot - start;
    if (len <= 0 || len > 63) return false;
    if (n + 1 + len + 1 > cap) return false;
    b[n++] = (uint8_t)len;
    for (int i = 0; i < len; i++) b[n++] = (uint8_t)name[start + i];
    start = dot + 1;
  }
  if (n + 1 > cap) return false;
  b[n++] = 0;
  return true;
}

static const uint16_t TYPE_A = 1;
static const uint16_t TYPE_SOA = 6;
static const uint16_t CLASS_IN = 1;
static const uint16_t CLASS_ANY = 255;

static String rcodeText(int rcode) {
  switch (rcode) {
    case 0:  return "NOERROR - the record was accepted";
    case 1:  return "FORMERR - the server disliked the message";
    case 2:  return "SERVFAIL - the server failed internally";
    case 3:  return "NXDOMAIN - the zone does not exist there";
    case 4:  return "NOTIMP - the server does not implement UPDATE";
    case 5:  return "REFUSED - the zone almost certainly requires secure "
                    "updates; allow nonsecure updates for it, or let DHCP "
                    "register the record instead";
    case 6:  return "YXDOMAIN - a name exists that should not";
    case 7:  return "YXRRSET - a record set exists that should not";
    case 8:  return "NXRRSET - a required record set is missing";
    case 9:  return "NOTAUTH - the server is not authoritative for that zone";
    case 10: return "NOTZONE - the name is outside the zone";
    default: return "RCODE " + String(rcode);
  }
}

String ddnsFqdn(const String &host, const String &zone) {
  if (zone.length() == 0) return host;
  return host + "." + zone;
}

/* ------------------------------------------------------------------ */

DdnsResult ddnsUpdate(IPAddress server, const String &zone,
                      const String &host, IPAddress ip, uint32_t ttl) {
  DdnsResult res;

  if (zone.length() == 0 || host.length() == 0) {
    res.message = "no zone or hostname configured";
    return res;
  }
  if ((uint32_t)server == 0) {
    res.message = "no DNS server configured";
    return res;
  }

  String fqdn = ddnsFqdn(host, zone);

  uint8_t buf[512];
  size_t n = 0;
  uint16_t id = (uint16_t)random(1, 65535);

  /* Header. Opcode 5 = UPDATE, in bits 11..14 of the flags word. */
  put16(buf, n, id);
  put16(buf, n, (uint16_t)(5 << 11));
  put16(buf, n, 1);  /* ZOCOUNT  - one zone          */
  put16(buf, n, 0);  /* PRCOUNT  - no prerequisites  */
  put16(buf, n, 2);  /* UPCOUNT  - delete, then add  */
  put16(buf, n, 0);  /* ADCOUNT                      */

  /* Zone section: the zone, and it must be asked for as SOA/IN. */
  if (!putName(buf, n, sizeof(buf), zone)) {
    res.message = "zone name could not be encoded";
    return res;
  }
  put16(buf, n, TYPE_SOA);
  put16(buf, n, CLASS_IN);

  /* Update 1: delete every existing A record for this name.
     CLASS=ANY with TTL 0 and no RDATA means "delete that RRset". */
  if (!putName(buf, n, sizeof(buf), fqdn)) {
    res.message = "host name could not be encoded";
    return res;
  }
  put16(buf, n, TYPE_A);
  put16(buf, n, CLASS_ANY);
  put32(buf, n, 0);
  put16(buf, n, 0);

  /* Update 2: add ours. */
  if (!putName(buf, n, sizeof(buf), fqdn)) {
    res.message = "host name could not be encoded";
    return res;
  }
  put16(buf, n, TYPE_A);
  put16(buf, n, CLASS_IN);
  put32(buf, n, ttl);
  put16(buf, n, 4);
  buf[n++] = ip[0];
  buf[n++] = ip[1];
  buf[n++] = ip[2];
  buf[n++] = ip[3];

  WiFiUDP udp;
  if (!udp.begin(0)) {
    res.message = "could not open a UDP socket";
    return res;
  }

  udp.beginPacket(server, 53);
  udp.write(buf, n);
  bool sent = udp.endPacket();
  res.sent = sent;
  if (!sent) {
    udp.stop();
    res.message = "the update could not be sent to " + server.toString();
    return res;
  }

  uint32_t deadline = millis() + 4000;
  int len = 0;
  while ((int32_t)(millis() - deadline) < 0) {
    len = udp.parsePacket();
    if (len > 0) break;
    delay(20);
  }

  if (len <= 0) {
    udp.stop();
    res.message = "sent to " + server.toString() + ":53, but it did not answer"
                  " within 4 s - check the address and that UDP 53 is open";
    return res;
  }

  uint8_t reply[64];
  int got = udp.read(reply, sizeof(reply));
  udp.stop();

  if (got < 4) {
    res.message = "the reply was too short to read";
    return res;
  }
  if (((uint16_t)reply[0] << 8 | reply[1]) != id) {
    res.message = "the reply did not match the request";
    return res;
  }

  res.answered = true;
  res.rcode = reply[3] & 0x0F;
  res.message = fqdn + " -> " + ip.toString() + ": " + rcodeText(res.rcode);
  return res;
}
