// Included from standard.cpp alongside its independent CoreText labels.
// The widget has no follow-up line. The map alone never supplies a turn.
void checkDashboardCards() {
    using namespace f15standard;
    using namespace cp::kombi;
    const auto turn = [](bool right, bool returning) {
        if (returning) return right ? Turn::uRight : Turn::uLeft;
        return right ? Turn::right : Turn::left;
    };
    const auto draw = [&](bool right, bool returning, bool split, bool night, int offset) {
        reset();
        if (returning)
            image.returnTurn(right, offset);
        else
            image.line(right, false, 0, 0, 0, offset);
        label("120 m", offset);
        if (split) image.toWidget();
        if (night)
            image.tint(51, 238);
        else
            image.tint(236, 16);
        image.mapBackground(night);
        // The route jog is deliberately in the opposite direction.
        if (split) image.make(right ? -1 : 1, 501, 348, 0, night);
    };
    int cases = 0, damaged = 0;
    for (bool right : {false, true}) {
        Turn reverse = turn(right, true);
        assert(agreeIcon(reverse, true, right ? DIR_UTURN_LEFT : DIR_UTURN_RIGHT, false, 0) == Turn::none);
        assert(agreeIcon(reverse, true, right ? DIR_RIGHT : DIR_LEFT, false, 0) == Turn::none);
        for (bool returning : {false, true}) {
            for (bool night : {false, true}) {
                for (int layout : {0, 1, 2}) {
                    const bool split = layout == 2;
                    const int offset = layout == 1 ? controlsShift : 0;
                    draw(right, returning, split, night, offset);
                    Reading a = read(storage);
                    assert(a.card.turn == turn(right, returning) && a.card.widget == split);
                    assert(a.card.unit == U_M && !strcmp(a.card.digits, "120"));
                    assert(a.map == Trace::absent && a.card.then == Turn::none);
                    assert(a.tone == (night ? Tone::dark : Tone::light));
                    session.begin(100);
                    session.push(203, 200, a);
                    expect(Phase::checking);
                    session.push(352, 350, read(storage));
                    expect(Phase::confirmed);
                    const int symbol = returning ? (right ? F15_VISUAL_UTURN_RIGHT : F15_VISUAL_UTURN_LEFT)
                                                 : (right ? F15_VISUAL_RIGHT : F15_VISUAL_LEFT);
                    assert(session.view.full.direction == symbol);
                    assert(session.view.full.layout == (split ? F15_VISUAL_DASHBOARD : F15_VISUAL_FULL));
                    assert(session.matches == !split && session.widgets == split && !session.shapes);
                    session.tick(1549);
                    expect(Phase::confirmed);
                    session.tick(1550);
                    expect(Phase::history);
                    assert(session.view.lastTurn == a.card.turn && session.view.seenAt == 350);
                    session.end();
                    expect(Phase::ended);
                    ++cases;
                    if (!returning) continue;
                    for (int defect = 0; defect < 9; ++defect) {
                        draw(right, returning, split, night, offset);
                        // Erase either leg, tip, arch, all return ink, or insert false branches.
                        for (int y = 0; y < 112; ++y)
                            for (int x = 0; x < 128; ++x) {
                                const int cx = right ? 127 - x : x;
                                const bool erase[] = {cx < 65 && y >= 46, cx > 65 && y >= 46, y >= 78,
                                                      y < 34, cx < 65, y == 60, false, false, false};
                                const bool add = (defect == 6 && y >= 54 && y <= 63 && cx >= 43 && cx <= 93) ||
                                                 (defect == 7 && cx > 64 && cx < 70 && y > 16 && y < 71);
                                const int at = (split ? imageBytes : 0) +
                                    ((primary.y + y + offset) * 832 + primary.x + x) * 4;
                                if (erase[defect]) std::memset(storage + at, night ? 51 : 236, 3);
                                if (add) std::memset(storage + at, night ? 238 : 16, 3);
                                if (defect == 8 && cx == 45 && y == 57) storage[at] = night ? 0 : 255;
                            }
                        auto bad = read(storage);
                        assert(bad.card.turn == Turn::none && !bad.card.digits[0]);
                        ++damaged;
                    }
                }
            }
        }
    }

    // Same visible text in two different layouts still needs two
    // advancing pictures from one of them. Repeat timestamps never help.
    draw(false, true, false, true, 0);
    const auto fullCard = read(storage);
    draw(false, true, true, true, 0);
    const auto dashboardCard = read(storage);
    session.begin(100);
    session.push(200, 200, fullCard);
    session.push(350, 350, dashboardCard);
    session.push(390, 350, dashboardCard);
    expect(Phase::checking);
    session.push(501, 500, dashboardCard);
    expect(Phase::confirmed);
    session.push(651, 650, fullCard);
    expect(Phase::history);
    assert(session.view.seenAt == 500 && session.view.lastTurn == Turn::uLeft);
    session.push(801, 800, fullCard);
    expect(Phase::confirmed);
    assert(session.widgets == 1 && session.matches == 1 && session.checked == 5);

    // Keep an apparent widget out of a transition with either full card.
    for (int offset : {0, controlsShift}) {
        draw(false, true, true, true, 0);
        image.line(true, false, 0, 0, 0, offset);
        assert(read(storage).map == Trace::ambiguous);
    }
    for (int defect = 0; defect < 5; ++defect) {
        draw(true, true, true, true, 0);
        if (defect == 0) image.mapBackground(true);
        if (defect == 1) image.rect(501, 385, 15, 0, 0x04afcc);
        if (defect == 2) image.rect(501, 400, 6, 0, 0x222222);
        if (defect == 3) image.rect(501, 400, 19, 0, 0x04afcc);
        if (defect == 4) image.rect(501, 410, 16, 0, 0x222222);
        const auto mixed = read(storage);
        assert(mixed.map == Trace::ambiguous && mixed.card.turn == Turn::none);
        session.push(981, 980, mixed);
        expect(Phase::empty);
    }
    draw(false, true, false, true, 0);
    image.make(1, 501, 348, 0, true);
    image.rect(465, 377, 9, 37, 0x04afcc); // adjacent cyan line at night
    assert(read(storage).map == Trace::ambiguous);

    // A broad dark region can be green, but it takes a substantial
    // set of neutral anchors too. A saturated or mixed panel is unknown.
    draw(true, true, false, true, 0);
    image.rect(529, 378, 77, 52, 0x195932);
    assert(read(storage).tone == Tone::dark);
    image.rect(529, 378, 77, 52, 0xcaa050);
    assert(read(storage).tone == Tone::unknown);
    image.rect(501, 378, 108, 52, 0x195932);
    assert(read(storage).tone == Tone::unknown);
    std::printf("Standard cards: %d pairs, %d damaged U-turns withheld, no cross-layout promotion.\n",
                cases, damaged);
}
