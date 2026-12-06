#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

// Shared LoRa application protocol for the collar and the gateway.
//
// Telemetry:
//   PET|ID=P1|SEQ=42|FIX=1|LAT=-6.362760|LNG=106.827050|SAT=8|BAT=87|HOP=0
//
// Command:
//   CMD|TGT=P1|ACT=FIND|N=5
//
// FIX=0 means the receiver must ignore LAT/LNG; the collar has no satellite fix.
// HOP counts mesh relays. A collar only relays a packet when HOP < MESH_MAX_HOPS.

#define PROTO_MAX_PAYLOAD 160
#define PROTO_ID_LEN 8

struct PetPacket {
  char id[PROTO_ID_LEN];
  uint32_t seq;
  bool fix;
  float lat;
  float lng;
  int sat;
  int battery;
  uint8_t hop;
};

struct PetCommand {
  char target[PROTO_ID_LEN];
  char action[8];
  int count;
};

inline void protoCopy(char *dst, size_t dstLen, const char *src) {
  if (dstLen == 0) return;
  strncpy(dst, src, dstLen - 1);
  dst[dstLen - 1] = '\0';
}

inline bool protoParsePet(const char *payload, PetPacket &out) {
  char id[PROTO_ID_LEN];
  int seq = 0, fix = 0, sat = 0, battery = 0, hop = 0;
  float lat = 0.0f, lng = 0.0f;

  int matched = sscanf(payload,
                       "PET|ID=%7[^|]|SEQ=%d|FIX=%d|LAT=%f|LNG=%f|SAT=%d|BAT=%d|HOP=%d",
                       id, &seq, &fix, &lat, &lng, &sat, &battery, &hop);
  if (matched != 9) return false;

  memset(&out, 0, sizeof(out));
  protoCopy(out.id, sizeof(out.id), id);
  out.seq = (uint32_t)seq;
  out.fix = fix != 0;
  out.lat = lat;
  out.lng = lng;
  out.sat = sat;
  out.battery = battery;
  out.hop = (uint8_t)hop;
  return true;
}

inline bool protoParseCommand(const char *payload, PetCommand &out) {
  char target[PROTO_ID_LEN];
  char action[8];
  int count = 0;

  int matched = sscanf(payload, "CMD|TGT=%7[^|]|ACT=%7[^|]|N=%d",
                       target, action, &count);
  if (matched != 3) return false;

  memset(&out, 0, sizeof(out));
  protoCopy(out.target, sizeof(out.target), target);
  protoCopy(out.action, sizeof(out.action), action);
  out.count = count;
  return true;
}

inline int protoFormatPet(char *out, size_t outLen, const PetPacket &p) {
  return snprintf(out, outLen,
                  "PET|ID=%s|SEQ=%lu|FIX=%d|LAT=%.6f|LNG=%.6f|SAT=%d|BAT=%d|HOP=%u",
                  p.id, (unsigned long)p.seq, p.fix ? 1 : 0,
                  p.lat, p.lng, p.sat, p.battery, (unsigned)p.hop);
}

inline int protoFormatCommand(char *out, size_t outLen, const PetCommand &c) {
  return snprintf(out, outLen, "CMD|TGT=%s|ACT=%s|N=%d",
                  c.target, c.action, c.count);
}

inline bool protoTargetMatches(const char *target, const char *myId) {
  if (strcasecmp(target, "ALL") == 0) return true;
  return strcasecmp(target, myId) == 0;
}
