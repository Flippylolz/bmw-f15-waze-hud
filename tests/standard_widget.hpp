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

    // At the right edge of a rounded digit the translucent widget can
    // add three barely visible pixels in the third antialias column.
    // Draw the label with Core Text. Locate its actual glyph edges so
    // this also exercises different advances across macOS versions.
    for (bool right : {false, true}) {
        for (int defect = 0; defect <= 21; ++defect) {
            const bool split = defect != 1, night = defect == 2 || defect == 14;
            draw(right, true, split, night, 0);
            if (defect == 14) {
                image.mapBackground(false); // Dark card over a bright map.
                image.make(right ? -1 : 1, 501, 348, 0, false);
            }
            auto *base = storage + (split ? imageBytes : 0);
            auto at = [&](int x, int y) {
                return base + ((distance.y + y) * f15standard::width + distance.x + x) * 4;
            };
            const int bg = night ? 51 : 236, sign = night ? 1 : -1;
            const int limit = (night ? 255 - bg : bg) / 10;
            int glyphs = 0, digit = 0, unit = 0;
            bool inside = false;
            for (int x = 0; x < distance.w; ++x) {
                int ink = 0;
                for (int y = 0; y < distance.h; ++y)
                    ink += sign * (*at(x, y) - bg) > limit * 5;
                if (ink >= 3 && !inside) ++glyphs;
                inside = ink >= 3;
                if (inside && glyphs == 3) digit = x;
                if (inside && glyphs == 4) unit = x;
            }
            assert(glyphs == 4 && digit > 0 && unit + 20 < distance.w);
            const int edge = defect == 3 ? unit : digit;
            auto shade = [&](int x, int y, int c) { std::memset(at(edge + x, y), bg + sign * c, 3); };
            for (int j = 0; j < distance.h; ++j) {
                const int dy = std::abs(j - 33);
                shade(1, j, std::max(0, 77 - dy * 6));
                shade(2, j, std::max(0, 44 - dy * 4));
                shade(3, j, std::max(0, limit + 2 - dy));
                shade(4, j, std::max(0, limit - 4 - dy));
            }
            if (defect == 4) shade(3, 32, limit + 3);  // Too dark.
            if (defect == 5) shade(3, 31, 0);          // Abrupt edge.
            if (defect == 6) shade(3, 31, limit + 1);  // Fourth pixel.
            if (defect == 7) {                        // Detached speck.
                shade(3, 32, limit);
                shade(3, 31, limit + 1);
            }
            if (defect == 8) *at(edge + 3, 33) = 40;  // Colored overlay.
            if (defect == 9) shade(2, 33, limit + 2);  // No outward falloff.
            if (defect == 10) shade(0, 33, 90);        // Missing solid edge.
            if (defect == 11) shade(4, 33, limit + 1); // No clear space.
            if (defect == 12)                         // Another faint column.
                for (int y = 38; y < 44; ++y) shade(4, y, limit + 1);
            if (defect == 13)                         // Faint i after m.
                for (int y = 22; y < 55; ++y)
                    std::memset(at(unit + 8, y), bg - 3, 6 * 4);
            if (defect == 15) *at(edge + 1, 33) = 80; // Tinted inner fringe.
            if (defect == 16) shade(3, 33, 155);      // One strong remnant.
            if (defect == 17)                         // A clipped leading digit.
                for (int j = 22; j < 42; ++j) std::memset(at(7, j), bg - 40, 3 * 4);
            if (defect == 18) *at(edge + 2, 50) = 80; // Tinted away from the peak.
            if (defect == 19) shade(1, 50, 180);      // Detached ink.
            if (defect == 20) shade(2, 50, 36);       // Detached faint mark.
            if (defect == 21)                         // A separate faded stroke.
                for (int j = 22; j < 42; ++j) std::memset(at(edge + 6, j), bg - 40, 3 * 4);
            const auto v = read(storage);
            if (!defect) {
                assert(v.card.widget && v.card.turn == turn(right, true) && v.card.unit == U_M);
                assert(std::strcmp(v.card.digits, "120") == 0);
                cp::waze::ParsedBanner card;
                card.dist_text = "120";
                card.unit = U_M;
                const FrameView frame(base, f15standard::width, widgetHeight,
                                      f15standard::width * 4, cp::waze::FMT_BGRX);
                using namespace f15card::detail;
                // A truncated strip cannot establish the required clear space.
                assert(!distance_evidence(frame, distance.x, distance.y, edge + 4, bg, card,
                                          34, DistanceUse::lightWidget));
                assert(!distance_evidence(frame, distance.x, distance.y, distance.w, bg, card, 34));
            } else {
                assert(v.card.turn == Turn::none && v.map == Trace::ambiguous);
            }
        }
    }

    // The compact card moves up when the lower tile grows. Never let a
    // single frame in each slot add up to a confirmed instruction.
    const auto lift = [] {
        std::memcpy(storage + compactOffset, storage + imageBytes + primary.y * f15standard::width * 4,
                    f15standard::width * compactHeight * 4);
    };
    for (bool right : {false, true}) for (bool returning : {false, true}) for (bool night : {false, true}) {
        draw(right, returning, true, night, 0);
        const auto regular = read(storage);
        lift();
        assert(read(storage).map == Trace::ambiguous); // Two complete arrows.
        std::memset(storage + imageBytes, 0, compactOffset - imageBytes);
        const auto compact = read(storage);
        assert(compact.card.widget && compact.card.compact && compact.card.turn == turn(right, returning));
        assert(!std::strcmp(compact.card.digits, "120") && compact.card.then == Turn::none);
        session.begin(100);
        session.push(200, 200, regular);
        session.push(350, 350, compact);
        expect(Phase::checking);
        session.push(500, 500, compact);
        expect(Phase::confirmed);
        session.push(650, 650, regular);
        expect(Phase::history);
        session.push(800, 800, regular);
        expect(Phase::confirmed);
        assert(session.widgets == 2 && !session.matches);
    }

    // Keep a complete card in place and reveal only the non-overlapping
    // part of another symbol in the other slot. Use no second label.
    for (bool compact : {false, true}) for (bool night : {false, true})
        for (bool returning : {false, true}) for (int contrast : {65, 115, 175}) {
            draw(true, !returning, true, night, 0);
            if (compact) lift();
            const int bg = night ? 51 : 236;
            const int base = compact ? imageBytes : compactOffset;
            const auto icon = compact ? primary : compactIcon;
            const auto frame = FrameView(storage + base, f15standard::width,
                                         compact ? widgetHeight : compactHeight, 832 * 4, cp::waze::FMT_BGRX);
            auto pixel = [&](int x, int y) { return storage + base + 4 * (832 * (icon.y + y) + icon.x + x); };
            if (returning) image.returnTurn(false);
            else image.line(false, false);
            const int offset = contrast == 65 ? -9 : contrast == 175 ? 9 : 0;
            const double scale = contrast == 65 ? .94 : contrast == 175 ? 1.06 : 1;
            for (int y = 0; y < 112; ++y) for (int x = 0; x < 128; ++x) {
                const bool unique = compact ? y >= 37 : y < 75;
                const int u = std::lround(64 + (x - 64 - offset) / scale);
                const int v = std::lround(56 + (y - 56 + offset) / scale);
                const bool ink = u >= 0 && u < 128 && v >= 0 && v < 112 &&
                                 storage[4 * (832 * (primary.y + v) + primary.x + u)];
                const int level = unique && ink ? bg + (night ? contrast : -contrast) : bg;
                std::memset(pixel(x, y), level, 3);
            }
            std::memset(storage + 4 * 832 * primary.y, bg, 4 * 832 * primary.h);
            assert(otherWidgetInk(frame, icon, !compact));
            assert(widgetMatch(storage).position == Widget::conflict);
            assert(read(storage).map == Trace::ambiguous);
            if (contrast == 115) {
                // A horizontal divider covers the first sample row.
                const int y = compact ? 40 : 1;
                std::memset(pixel(0, y), night ? 230 : 32, 128 * 4);
                assert(otherWidgetInk(frame, icon, !compact));
                assert(read(storage).map == Trace::ambiguous);
            }
            if (contrast == 175) for (int mark : {60, 175}) for (int span : {3, 6}) {
                // Detached marks at either contrast must not cancel the
                // conflict or renew the old cue beyond its first deadline.
                for (int j = 0; j < 22; ++j) for (int x = 8; x < 8 + span; ++x)
                    std::memset(pixel(x, (compact ? 58 : 33) + j), bg + (night ? mark : -mark), 3);
                assert(otherWidgetInk(frame, icon, !compact));
                assert(read(storage).map == Trace::ambiguous);
            }
            // Replace the entire second symbol with a colored region
            // and a solid block. Neither by itself resembles an arrow.
            for (int y = compact ? 37 : 0; y < (compact ? 112 : 75); ++y)
                for (int x = 0; x < 128; ++x) {
                    std::memset(pixel(x, y), bg, 3);
                    if (x < 15) std::memset(pixel(x, y), night ? 236 : 16, 3);
                    if (x > 118) *pixel(x, y) = night ? 255 : 0;
                }
            assert(!otherWidgetInk(frame, icon, !compact));
            assert(read(storage).card.turn == turn(true, !returning));
            // A contrasting divider with no turn on either edge still
            // leaves the other slot empty, even on a two-tone field.
            std::memset(pixel(0, compact ? 40 : 1), night ? 230 : 32, 128 * 4);
            assert(!otherWidgetInk(frame, icon, !compact));
            assert(read(storage).card.turn == turn(true, !returning));
        }

    // At the lower edge of a sliding card, only a short stem remains
    // visible. It has to cover the core without any unexplained ink.
    for (bool right : {false, true}) {
        draw(!right, true, true, true, 0);
        lift();
        std::memset(storage + imageBytes, 51, compactOffset - imageBytes);
        image.line(right, false);
        for (int y = 37; y < 112; ++y) for (int x = 0; x < 128; ++x) {
            const int u = std::lround(64 + (x - 63) / .94);
            const int v = std::lround(56 + (y - 49) / .94);
            const bool ink = u >= 0 && u < 128 && v < 112 &&
                             storage[4 * (832 * (primary.y + v) + primary.x + u)];
            std::memset(storage + imageBytes + 4 * (832 * (primary.y + y) + primary.x + x),
                        ink ? 180 : 51, 3);
        }
        std::memset(storage + 4 * 832 * primary.y, 0, 4 * 832 * primary.h);
        assert(read(storage).map == Trace::ambiguous);
    }

    // At the minimum supported size, a small pattern with one distant
    // outlier does not meet the exact-fit rule on the raw mask.
    {
        uint64_t bits[rows]{};
        const Fragment p(false, true, .94);
        int samples = 0;
        for (int j = 13; j + 2 < rows; ++j) {
            bits[j] = p.core[j + 2];
            samples += __builtin_popcountll(bits[j]);
        }
        for (int j = 13; j + 2 < rows; ++j) for (int x = 0; x < cols && samples < 48; ++x) {
            const auto one = uint64_t(1) << x;
            if ((p.outer[j + 2] & one) && !(bits[j] & one)) {
                bits[j] |= one;
                ++samples;
            }
        }
        assert(samples == 48 && competingWidget(bits, samples, 13, rows));
        bits[23] |= uint64_t(1) << 41;
        assert(!competingWidget(bits, samples + 1, 13, rows));
        assert(widgetConflict(bits, samples + 1, 13, rows));
        bits[34] = (uint64_t(1) << cols) - 1; // divider outside the stem
        assert(widgetConflict(bits, samples + 1 + cols, 13, rows));
        bits[35] = bits[34]; // mostly background, decline a second pass
        assert(!widgetConflict(bits, samples + 1 + 2 * cols, 13, rows));

        // A solid pause control remains a non-match before and after a
        // detached speck is removed. No positive turn can come from it.
        uint64_t pause[rows]{};
        for (int j = 14; j < 26; ++j) pause[j] = (uint64_t(7) << 14) | (uint64_t(7) << 24);
        assert(!widgetConflict(pause, 72, 13, rows));
        pause[30] = 1;
        assert(!widgetConflict(pause, 73, 13, rows));
    }

    // A compact arrow fading over a full card vetoes it before either
    // distance can be presented, even without the Dashboard map marker.
    draw(false, true, true, true, 0);
    lift();
    std::memset(storage, 0, compactOffset);
    image.line(true, false);
    label("120 m");
    for (int j = 0; j < compactHeight; ++j)
        for (int x = 0; x < 128; ++x) {
            auto *p = storage + compactOffset + (832 * j + compactIcon.x + x) * 4;
            std::memset(p, p[0] * 7 / 16, 3);
        }
    assert(widgetMatch(storage).position == Widget::none);
    assert(read(storage).map == Trace::ambiguous);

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
