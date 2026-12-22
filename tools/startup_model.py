"""Replay synthetic guidance-only startup observations from the beta.7 reference."""
import sys

STANDARD = ("base", "base_hud", "6wb", "6wb_hud", "hud_only")
V6F1 = ("6wa", "6wa_nohud")
STEP, STABLE, BUDGET = 10, 120, 900
POLLS = BUDGET // STEP
WINDOW = STABLE // STEP + 1
# None means no UI observed. A and B stand for different instances of the UI.
SAMPLES = {
    "stable": ("A",) * WINDOW,
    "interrupted": ("A",) * (WINDOW - 1),
    "absent": (None,) * POLLS,
    "changing": ("A", "B") * (POLLS // 2),
    "late": (None,) * (POLLS - WINDOW) + ("A",) * WINDOW,
    "too-late": (None,) * (POLLS - WINDOW + 1) + ("A",) * WINDOW,
}
EVENTS = (*SAMPLES, "planned", "running")


def stable_at(samples):
    """Return elapsed seconds at the first qualifying sample, or None."""
    previous = None
    since = 0
    for now, identity in zip(range(0, BUDGET, STEP), samples):
        if identity is None or identity != previous:
            previous, since = identity, now
        elif now - since >= STABLE:
            return now
    return None


def replay(events):
    """Model the standard profile with the optional guidance plugin present."""
    boot = strikes = 0
    pending = planned = suppressed = False
    for event in events:
        if event == "running":
            yield "UI already running. No new boot."
            continue
        if event == "planned":
            planned = True
            yield "Planned restart recorded for the next boot."
            continue
        boot += 1
        strikes = strikes + 1 if pending and not planned else 0
        planned = False
        action = ""
        if strikes == 3:
            action = " Three more prior failures in safe mode." if suppressed else " Entered safe mode."
            suppressed = True
            strikes = 0
        elapsed = stable_at(SAMPLES[event])
        pending = elapsed is None
        outcome = "pending" if pending else f"stable at {elapsed}s"
        guidance = "suppressed" if suppressed else "unchanged"
        yield (f"Boot {boot} ({event}) | stored strikes {strikes} | optional guidance {guidance}"
               f" | {outcome}.{action}")


def main(args):
    if (not 2 <= len(args) <= 33 or args[0] not in (*STANDARD, *V6F1, "unknown")
            or any(event not in EVENTS for event in args[1:])):
        print("Usage  startup_model.py PROFILE EVENT [EVENT ...] (1 to 32 events)")
        print("Profiles", *STANDARD, *V6F1, "unknown")
        print("Events", *EVENTS)
        return 2
    profile, *events = args
    print(f"SIMULATION ONLY | beta.7 guidance-only | {profile} | Vehicle safety unverified.")
    if profile in V6F1:
        print("V6F1 lacks the newer startup guard. No simulation available.")
        return 1
    if profile == "unknown":
        print("Unknown profile. No startup protection assumed.")
        return 1
    for line in replay(events):
        print(line)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
