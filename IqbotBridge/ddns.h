/*
  ddns.h  -  register this board's A record with a DNS server

  Two mechanisms, because Windows DNS can be set up either way:

  1. DHCP. Setting the hostname before WiFi.begin() puts DHCP option 12
     in the request. A Windows DHCP server configured to update DNS on
     a client's behalf - the usual default in an AD domain - then
     creates the A record itself. Nothing here is needed for that; see
     setHostname() in the sketch.

  2. RFC 2136 dynamic update, implemented below. The board sends a DNS
     UPDATE straight to the server: delete any existing A records for
     the name, then add ours. This is what this file does.

  An AD-integrated zone set to "Secure only" will answer REFUSED,
  because secure updates need GSS-TSIG and a domain machine account,
  which a microcontroller has no way to produce. That is reported back
  plainly rather than retried - the fix is server side, either allowing
  nonsecure updates for the zone or letting DHCP do the registering.
*/

#pragma once

#include <Arduino.h>
#include <IPAddress.h>

/** Outcome of one update attempt, for display in the UI. */
struct DdnsResult {
  bool sent = false;      /* the packet went out */
  bool answered = false;  /* the server replied */
  int  rcode = -1;        /* DNS RCODE from the reply */
  String message;         /* human-readable summary */
};

/**
 * Send an RFC 2136 UPDATE adding host.zone -> ip.
 *
 * @param server  the authoritative DNS server, e.g. 10.0.0.10
 * @param zone    the zone to update, e.g. "domain.local"
 * @param host    the leaf name, e.g. "iqbot"
 * @param ip      the address to publish
 * @param ttl     record TTL in seconds
 */
DdnsResult ddnsUpdate(IPAddress server, const String &zone,
                      const String &host, IPAddress ip, uint32_t ttl = 300);

/** "iqbot.domain.local", or just "iqbot" when no zone is configured. */
String ddnsFqdn(const String &host, const String &zone);
