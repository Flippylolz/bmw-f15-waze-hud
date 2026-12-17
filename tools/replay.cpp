// One-process host replay of a decoded CarPlay secondary picture stream.
// No timing, routing, or vehicle identity can be inferred from raw I420.
#include "f15_stream.hpp"
#include "f15_recovery_file.h"
#include <csignal>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unistd.h>

namespace {
using namespace f15;
using Count = unsigned long long;

// The upstream callback table has no context argument. This command runs one
// serial stream per invocation and copies the pixels before returning.
uint8_t surface[FrameBytes];
Count cards, releases;

int accept_picture(const uint8_t* pixels, unsigned width, unsigned height, int x, int y) {
  if (!pixels || width != W || height != H || x || y) return -1;
  std::memcpy(surface, pixels, FrameBytes);
  ++cards;
  return 1;
}

void idle() {}

void withdraw() {
  std::memset(surface, 0, FrameBytes);
  ++releases;
}

bool emit() {
  return std::fwrite(surface, 1, FrameBytes, stdout) == FrameBytes && !std::fflush(stdout);
}

int usage() {
  std::fprintf(stderr,
    "Usage: build/replay i420 FPS < secondary.i420 > hud.bgra\n"
    "FPS is 1 to 120. Input is 288 x 150, full-range planar I420.\n"
    "Output is 286 x 150 BGRA. A visible final card is followed by black.\n");
  return 2;
}
void record(const f15_incident& incident) {
  const int saved = f15_rescue_file(nullptr, &incident);
  std::fprintf(stderr, "Replay failed. %s\n", saved ?
               "Saved .f15-recovery/last-incident.json" : "Recovery log unavailable.");
}

int replay(int argc, char** argv, std::unique_ptr<PlayerStream>& stream, f15_incident& incident) {
  if (argc != 3 || std::strcmp(argv[1], "i420") || isatty(STDIN_FILENO) ||
      isatty(STDOUT_FILENO)) return usage();
  unsigned fps = 0;
  for (const char* p = argv[2]; *p; ++p) {
    if (*p < '0' || *p > '9') return usage();
    fps = fps * 10 + unsigned(*p - '0');
    if (fps > 120) return usage();
  }
  if (!fps) return usage();

  // A downstream viewer can close its pipe at any time. Report the failed
  // write through the same cleanup path as a full output disk.
  std::signal(SIGPIPE, SIG_IGN);
  std::memset(surface, 0, FrameBytes);
  cards = releases = 0;
  pip::HvIo io{};
  io.picture = accept_picture;
  io.idle = idle;
  io.end = withdraw;
  stream.reset(new PlayerStream(1, io));
  const Selection cfg{State::Ready, {"bmw-f15-6wa", true, true, true, true, 0, 0, W, H}, {}};
  constexpr unsigned Y = SourceW * H, UV = Y / 4;
  uint8_t frame[PlanarBytes];
  const H264Pic pic{frame, frame + Y, frame + Y + UV, SourceW, H, SourceW, SourceW/2};
  Count frames = 0, rejected = 0, written = 0;
  uint64_t& now = incident.tick_ms;
  uint32_t problem = 0;
  unsigned fraction = 0;
  int status = 0;
  for (;;) {
    incident.stage = F15_STAGE_INPUT;
    const auto bytes = std::fread(frame, 1, sizeof frame, stdin);
    if (std::ferror(stdin)) {
      std::fprintf(stderr, "Input read failed.\n");
      problem = F15_STAGE_INPUT;
      status = 1;
      break;
    }
    if (bytes != sizeof frame) {
      if (bytes || !frames) {
        std::fprintf(stderr, "Expected whole %u-byte frames and at least one frame.\n", unsigned(PlanarBytes));
        status = 2;
      }
      break;
    }
    ++frames;
    const Decoded decoded{1, Feed::Secondary, now, 1, &pic, {Y, UV, UV}};
    incident.stage = F15_STAGE_ENCODE;
    if (stream->step(cfg, &decoded, now) == Delivery::Rejected) {
      ++rejected;
      status = 4;
      // An oversized card is an ordinary rejection. An invalid size query
      // means the encoder itself failed. Send black once and stop.
      if (stream->encoding_failed()) problem = F15_STAGE_ENCODE;
    }
    incident.stage = F15_STAGE_OUTPUT;
    if (!emit()) {
      problem = F15_STAGE_OUTPUT;
      status = 1;
      break;
    }
    ++written;
    if (problem) break;
    // Keep the fractional milliseconds so even 120 fps has exact cadence.
    fraction += 1000;
    now += fraction / fps;
    fraction %= fps;
  }
  incident.stage = F15_STAGE_SHUTDOWN;
  const bool visible = stream->showing();
  stream->step(cfg, nullptr, now, true);
  // Never retry a failed write or emit a partial input picture.
  if (visible && written == frames) {
    incident.stage = F15_STAGE_OUTPUT;
    if (emit()) ++written;
    else {
      problem = F15_STAGE_OUTPUT;
      status = 1;
    }
  }
  if (problem) {
    incident.stage = problem;
    record(incident);
  }
  std::fprintf(stderr, "frames=%llu cards=%llu blank=%llu rejected=%llu clears=%llu output=%llu\n",
               frames, cards, frames - cards, rejected, releases, written);
  return status;
}
}  // namespace

int main(int argc, char** argv) {
  f15_incident incident{F15_INCIDENT_ABI, F15_AREA_REPLAY, F15_STAGE_SETUP, F15_REASON_FAILURE, 0};
  std::unique_ptr<f15::PlayerStream> stream;
  try {
    return replay(argc, argv, stream, incident);
  } catch (...) {
    // This local sink owns its pixels. Never repeat an interrupted output.
    if (stream && stream->showing()) {
      withdraw();
      if (incident.stage != F15_STAGE_OUTPUT) emit();
    }
    incident.reason = F15_REASON_EXCEPTION;
    record(incident);
    return 1;
  }
}
