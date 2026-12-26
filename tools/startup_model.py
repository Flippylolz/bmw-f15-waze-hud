"""Compare synthetic guidance-only startup observations by watcher version."""
import sys

STANDARD = ("base", "base_hud", "6wb", "6wb_hud", "hud_only")
V6F1 = ("6wa", "6wa_nohud")
STABLE_FLAGS = ("--v1.1.0", "--v1.1.0-safe")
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


def replay(events, *, safe_mode=False):
    """Assume healthy storage, the optional component and a running watcher."""
    boot = strikes = 0
    pending = planned = False
    suppressed = safe_mode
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
    # 6WA is outside the earlier policy. Never infer a guard from a profile.
    version = args[0] if args and args[0] in STABLE_FLAGS else None
    if version:
        args = args[1:]
    if (not 2 <= len(args) <= 33 or args[0] not in (*STANDARD, *V6F1, "unknown")
            or any(event not in EVENTS for event in args[1:])):
        print("Usage  startup_model.py [--v1.1.0 | --v1.1.0-safe] PROFILE EVENT [EVENT ...] (1 to 32 events)")
        print("Profiles", *STANDARD, *V6F1, "unknown")
        print("Events", *EVENTS)
        return 2
    profile, *events = args
    safe = version == "--v1.1.0-safe"
    label = "v1.1.0 with prior safe mode" if safe else "v1.1.0" if version else "beta.7"
    print(f"SIMULATION ONLY | {label} guidance-only | {profile} | Vehicle safety unverified.")
    if profile in V6F1 and not version:
        print("V6F1 lacks the newer startup guard. No simulation available.")
        return 1
    if profile == "unknown":
        print("Unknown profile. No startup protection assumed.")
        return 1
    for line in replay(events, safe_mode=safe):
        print(line)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
