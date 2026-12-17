// macOS-only fault injection at the stdio and encoder boundaries.
#include "f15_recovery_file.h"
#include "render.h"
namespace {
unsigned encodes, throw_at, fail_at;
int measure(const struct chs_picture* p, uint8_t* out, uint32_t cap) {
  ++encodes;
  if (encodes == throw_at) throw 404;
  if (encodes == fail_at) return 0;
  return chs_f15_rle32(p, out, cap);
}
}
#define chs_f15_rle32 measure
#include "f15_stream.hpp"
#undef chs_f15_rle32
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unistd.h>
#include <vector>

namespace {
int terminal = -1;
int fake_isatty(int fd) {
  if (terminal == -2) throw 12;
  return terminal == fd;
}
FILE *input_file, *output_file;
bool throw_output, unavailable;
FILE* destination() {
  if (throw_output) throw 36;
  return output_file;
}
unsigned saves;
f15_incident saved;
int capture(void* context, const f15_incident* event) {
  assert(!context && event && event->version == F15_INCIDENT_ABI && event->area == F15_AREA_REPLAY);
  ++saves;
  saved = *event;
  return unavailable ? 0 : 1;
}

struct Input {
  std::vector<uint8_t> data;
  size_t position;
  bool bad_eof;
};
int read_chunk(void* file, char* dst, int size) {
  auto& input = *static_cast<Input*>(file);
  if (input.position == input.data.size() && input.bad_eof) {
    errno = EIO;
    return -1;
  }
  size_t n = std::min(input.data.size() - input.position, size_t(size));
  std::memcpy(dst, input.data.data() + input.position, n);
  input.position += n;
  return int(n);
}
int write_chunk(void* context, const char*, int length) {
  auto& remaining = *static_cast<size_t*>(context);
  if (size_t(length) > remaining) {
    errno = ENOSPC;
    return -1;
  }
  remaining -= size_t(length);
  return length;
}
}  // namespace

#undef stdin
#undef stdout
#define stdin input_file
#define stdout destination()
#define f15_rescue_file capture
#define isatty fake_isatty
#define main replay_main
#include "../tools/replay.cpp"
#undef main
#undef f15_rescue_file
#undef isatty
#undef stdout
#undef stdin

int main(int argc, char** argv) {
  using namespace f15;
  assert(argc == 2);
  char command[] = "replay", format[] = "i420", rate[] = "10";
  char* args[] = {command, format, rate, nullptr};
  for (int fd : {STDIN_FILENO, STDOUT_FILENO}) {
    terminal = fd;
    assert(replay_main(3, args) == 2);
  }
  assert(!saves);
  terminal = -2;  // throw before a player is created
  unavailable = true;
  assert(replay_main(3, args) == 1 && saves == 1);
  assert(saved.reason == F15_REASON_EXCEPTION && saved.stage == F15_STAGE_SETUP);
  unavailable = false;
  terminal = -1;
  assert(accept_picture(nullptr, W, H, 0, 0) < 0);
  uint8_t sample = 0;
  assert(accept_picture(&sample, W + 1, H, 0, 0) < 0);
  assert(accept_picture(&sample, W, H + 1, 0, 0) < 0);
  assert(accept_picture(&sample, W, H, 1, 0) < 0);
  assert(accept_picture(&sample, W, H, 0, -1) < 0);

  std::vector<uint8_t> source(SourceBytes);
  auto file = std::fopen(argv[1], "rb");
  assert(file && std::fread(source.data(), 1, SourceBytes, file) == SourceBytes);
  assert(!std::fclose(file));
  Input in{std::vector<uint8_t>(PlanarBytes, 128), 0, false};
  for (unsigned i = 0; i < SourceW * H; ++i) in.data[i] = source[4 * i + 1];

  auto inject = [&](bool buffered, size_t capacity, bool bad_eof) {
    in.position = 0;
    in.bad_eof = bad_eof;
    input_file = funopen(&in, read_chunk, nullptr, nullptr, nullptr);
    output_file = funopen(&capacity, nullptr, write_chunk, nullptr, nullptr);
    std::vector<char> buf(FrameBytes + 1);
    assert(input_file && output_file);
    assert(!setvbuf(output_file, buf.data(), buffered ? _IOFBF : _IONBF, buf.size()));
    saves = encodes = 0;
    assert(replay_main(3, args) == (fail_at ? 4 : 1));
    assert(saves == 1);
    assert(saved.reason == unsigned(throw_at || throw_output ? F15_REASON_EXCEPTION : F15_REASON_FAILURE));
    const unsigned expected = throw_at == 1 ? 0 : 1;
    assert(cards == expected && releases == expected);
    assert(std::all_of(surface, surface + FrameBytes, [](uint8_t pixel){ return pixel == 0; }));
    std::fclose(input_file);
    std::fclose(output_file);
    return capacity;
  };
  inject(false, 0, false);            // direct write fails
  assert(saved.stage == F15_STAGE_OUTPUT && saved.tick_ms == 0);
  inject(true, 0, false);             // flush fails
  assert(saved.stage == F15_STAGE_OUTPUT);
  inject(false, FrameBytes, false);   // only the trailing blackout fails
  assert(saved.stage == F15_STAGE_OUTPUT && saved.tick_ms == 100);
  inject(false, FrameBytes*2, true);  // read error after a complete frame
  assert(saved.stage == F15_STAGE_INPUT && saved.tick_ms == 100);
  throw_output = true;
  inject(false, 0, false);
  assert(saved.stage == F15_STAGE_OUTPUT);
  throw_output = false;
  throw_at = 1;
  inject(false, 0, false);
  assert(saved.stage == F15_STAGE_ENCODE && saved.tick_ms == 0);
  in.data.resize(PlanarBytes * 3);
  for (unsigned n : {1, 2}) std::memcpy(in.data.data() + n*PlanarBytes, in.data.data(), PlanarBytes);
  throw_at = 2;
  assert(inject(false, FrameBytes*2, false) == 0);
  assert(saved.stage == F15_STAGE_ENCODE && saved.tick_ms == 100 && encodes == 2);
  throw_at = 0;
  fail_at = 2;
  assert(inject(false, FrameBytes*2, false) == 0);
  assert(saved.stage == F15_STAGE_ENCODE && saved.tick_ms == 100 && encodes == 2);
  std::puts("Replay rejected terminal I/O and malformed output and cleared on read, write and flush errors.");
}
