// Host replay CLI (T6): turns a capture file into the serial line format.
//
// Input: JSONL, one object per line:
//   {"ts_ms": 1234, "source": "advertisement", "rssi": -62,
//    "unit": "unit-0001", "adv_hex": "02010606ff2b0201fe03"}
//
// Output: one tpms::format_slot_line per event, then per-unit activity lines.
// No JSON library: the five fields are the only ones, hand-parsed.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "tpms/protocol.h"
#include "tpms/state.h"
#include "tpms/report.h"

namespace {

bool hex_to_bytes(const std::string& hex, uint8_t* out, size_t cap, size_t* len) {
  std::string compact;
  compact.reserve(hex.size());
  for (char c : hex) {
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
    compact.push_back(c);
  }
  if (compact.size() % 2 != 0) return false;
  size_t n = compact.size() / 2;
  if (n > cap) return false;
  for (size_t i = 0; i < n; ++i) {
    unsigned v = 0;
    for (int k = 0; k < 2; ++k) {
      char c = compact[i * 2 + k];
      v <<= 4;
      if (c >= '0' && c <= '9') v |= static_cast<unsigned>(c - '0');
      else if (c >= 'a' && c <= 'f') v |= static_cast<unsigned>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') v |= static_cast<unsigned>(c - 'A' + 10);
      else return false;
    }
    out[i] = static_cast<uint8_t>(v);
  }
  *len = n;
  return true;
}

// Extract "key": value for the five known keys. Returns "" when absent.
std::string json_field(const std::string& line, const char* key) {
  std::string needle = std::string("\"") + key + "\":";
  size_t pos = line.find(needle);
  if (pos == std::string::npos) return "";
  pos += needle.size();
  while (pos < line.size() && (line[pos] == ' ' || line[pos] == '\t')) ++pos;
  if (pos >= line.size()) return "";
  if (line[pos] == '"') {
    size_t end = line.find('"', pos + 1);
    if (end == std::string::npos) return "";
    return line.substr(pos + 1, end - pos - 1);
  }
  size_t end = pos;
  while (end < line.size() && line[end] != ',' && line[end] != '}') ++end;
  while (end > pos && (line[end - 1] == ' ' || line[end - 1] == '\t')) --end;
  return line.substr(pos, end - pos);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: tpms_replay <capture.jsonl|->\n");
    return 2;
  }
  FILE* in = std::strcmp(argv[1], "-") == 0 ? stdin : std::fopen(argv[1], "r");
  if (!in) {
    std::fprintf(stderr, "cannot open %s\n", argv[1]);
    return 2;
  }

  const size_t kMaxSlots = 4;
  tpms::SensorSlot slots[kMaxSlots] = {
      {0, tpms::SlotConfig{}}, {1, tpms::SlotConfig{}},
      {2, tpms::SlotConfig{}}, {3, tpms::SlotConfig{}},
  };
  std::string unit_ids[kMaxSlots];
  size_t slot_count = 0;
  uint32_t last_ts = 0;
  char line[1024];
  char buf[512];

  while (std::fgets(line, sizeof(line), in)) {
    std::string s(line);
    if (s.empty() || s[0] == '#') continue;
    std::string adv_hex = json_field(s, "adv_hex");
    std::string unit = json_field(s, "unit");
    std::string source = json_field(s, "source");
    std::string rssi = json_field(s, "rssi");
    std::string ts = json_field(s, "ts_ms");
    if (adv_hex.empty()) continue;

    uint8_t adv[tpms::kMaxFrameLen * 2];
    size_t adv_len = 0;
    if (!hex_to_bytes(adv_hex, adv, sizeof(adv), &adv_len)) continue;

    tpms::Source src = source == "replay" ? tpms::Source::replay
                                          : tpms::Source::advertisement;
    long rssi_val = rssi.empty() ? 0 : std::strtol(rssi.c_str(), nullptr, 10);
    uint32_t ts_val = ts.empty() ? last_ts : static_cast<uint32_t>(
                                  std::strtoul(ts.c_str(), nullptr, 10));
    last_ts = ts_val;

    size_t slot = slot_count;
    for (size_t i = 0; i < slot_count; ++i) {
      if (unit_ids[i] == unit) { slot = i; break; }
    }
    if (slot == slot_count && slot < kMaxSlots) {
      unit_ids[slot] = unit;
      ++slot_count;
    }
    if (slot >= kMaxSlots) continue;  // more units than slots: ignore extras

    tpms::Reading reading = tpms::decode_advertisement(
        adv, adv_len, tpms::kDefaultProfile, src,
        static_cast<int16_t>(rssi_val), ts_val);
    slots[slot].observe(reading);
    size_t n = tpms::format_slot_line(slots[slot], ts_val, buf, sizeof(buf));
    if (n) std::fputs(buf, stdout);
    std::fputc('\n', stdout);
  }
  if (in != stdin) std::fclose(in);

  std::fputc('\n', stdout);
  for (size_t i = 0; i < slot_count; ++i) {
    size_t n = tpms::format_activity_line(slots[i], last_ts, buf, sizeof(buf));
    if (n) std::fputs(buf, stdout);
    std::fputc('\n', stdout);
  }
  return 0;
}
