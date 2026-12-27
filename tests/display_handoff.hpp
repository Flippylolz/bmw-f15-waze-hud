// Simulated display owner. Only public SDK calls supply or consume a turn.
// No timing, data or device in this file comes from a car.
#pragma once
namespace delivery_test {
static f15_maneuver_session producer;
static f15_display consumer;
static f15_display_ticket ticket;
static constexpr uint64_t base = (uint64_t(1)<<35) + 10;
static constexpr uint64_t epoch = base+29;
static constexpr uint64_t due = base+1220;

static f15_display_status current(uint64_t at, unsigned step = 1) {
    return {{101,8,at-1,at,1,1,F15_MANEUVER_AVAILABLE},epoch,step};
}

static void empty(f15_provider_result r, unsigned code) {
    assert(!r.display.bgra && r.display.clear && !r.display.expires_ms && !r.wake_ms);
    assert(r.display.event==code && !r.output && !r.length);
}

static void begin() {
    assert(f15_display_open(&consumer,base,101,8,epoch));
    assert(f15_maneuver_open(&producer,base,101,8));
}

static f15_display_status post(uint64_t at, unsigned metres = 120, unsigned step = 1) {
    f15_maneuver_sample r={{101,8,at,at+2,1,1,F15_MANEUVER_AVAILABLE},at+1,step,
                           F15_MANEUVER_UTURN_LEFT,metres};
    assert(!f15_read_terminal(f15_maneuver_push(&producer,at+3,&r).display.event));
    return current(at+4,step);
}

static f15_provider_result submit(uint64_t at, unsigned metres = 120, unsigned step = 1) {
    auto s=post(at,metres,step);
    return f15_display_offer(&consumer,at+4,&s,&producer,&ticket);
}

static void queued() {
    begin();
    empty(submit(base+10),F15_READ_CLEAR);
    assert(!ticket.destination && !ticket.route_ms);
    auto waiting=submit(base+20);
    assert(!waiting.display.bgra && !waiting.display.clear && !waiting.display.expires_ms);
    assert(ticket.destination==epoch && ticket.route_ms==base+20 && waiting.wake_ms==due);
}

static void visible() {
    queued();
    auto status=current(base+30);
    auto result=f15_display_take(&consumer,base+30,&status,ticket);
    const auto &image=result.display;
    assert(image.event==F15_READ_BITMAP && image.bgra && !image.clear && result.wake_ms==due);
    assert(image.expires_ms==due && image.bgra!=producer.card.surface);
    assert(!std::memcmp(image.bgra,producer.card.surface,F15_READ_BYTES));
}

static void cleared() {
    assert(!consumer.queued_until && !consumer.visible_until);
    for (auto v:consumer.surface) assert(!v);
}

static void lifetime() {
    // Silent stall, no producer calls and no observed stop. The consumer
    // honors the original deadline even with continuing owner heartbeats.
    visible();
    auto s=current(due-1);
    auto before=f15_display_tick(&consumer,due-1,&s);
    assert(before.wake_ms==due && !before.display.clear && before.display.expires_ms==due);
    assert(!before.display.bgra && before.display.event==F15_READ_NONE);
    empty(f15_display_tick(&consumer,due,&s),F15_READ_EXPIRED);
    cleared();
    empty(f15_display_take(&consumer,due,&s,ticket),F15_READ_REVOKED);
    cleared();

    queued();
    empty(f15_display_tick(&consumer,due,&s),F15_READ_EXPIRED);
    cleared();
    // A newer pending handoff can survive an older image timing out.
    visible();
    auto p=submit(base+80);
    assert(!p.display.bgra && p.wake_ms==due && p.display.expires_ms==due);
    auto old=f15_display_tick(&consumer,due,&s);
    assert(old.display.clear && old.display.event==F15_READ_EXPIRED && old.wake_ms==due+60);
    auto fresh=current(due+1);
    auto next=f15_display_take(&consumer,due+1,&fresh,ticket);
    assert(next.display.bgra && next.wake_ms==due+60 && !next.display.clear);
    empty(f15_display_tick(&consumer,due+60,&fresh),F15_READ_EXPIRED);
    cleared();

    // A step change retracts queued or visible pixels immediately.
    visible();
    auto step=current(base+40,2);
    empty(f15_display_tick(&consumer,base+40,&step),F15_READ_CLEAR);
    cleared();
    empty(submit(base+50,120,2),F15_READ_CLEAR);
    assert(!ticket.route_ms && submit(base+60,120,2).wake_ms==due+40);
    step=current(base+70,2);
    assert(f15_display_take(&consumer,base+70,&step,ticket).display.bgra);
    empty(submit(base+80,110,2),F15_READ_CLEAR);
    cleared();
    empty(f15_display_stop(&consumer,F15_READ_END),F15_READ_END);

    // Take and old expiry in a single call still require clear first.
    visible();
    submit(base+100);
    s=current(due);
    auto swap=f15_display_take(&consumer,due,&s,ticket);
    assert(swap.display.bgra && swap.display.clear && swap.wake_ms==due+80);
    // Duplicate completions never renew the same display.
    empty(f15_display_take(&consumer,due,&s,ticket),F15_READ_REVOKED);
    cleared();
}

static void vetoes() {
    // Veto before enqueue, while queued, or after presentation, with a
    // fresh, otherwise plausible owner observation. No queued work survives.
    for (int side=0;side<3;++side) for (unsigned i=0;i<17;++i) {
        if (!side) { begin(); post(base+10); }
        else if (side==1) queued();
        else visible();
        auto s=current(base+40);
        unsigned event=F15_READ_REVOKED;
        switch(i) {
        case 0: ++s.destination; break;
        case 1: ++s.owner.session; break;
        case 2: ++s.owner.generation; break;
        case 3: s.owner.priority=F15_MANEUVER_BMW; event=F15_READ_FACTORY; break;
        case 4: s.owner.priority=F15_MANEUVER_WARNING; event=F15_READ_YIELD; break;
        case 5: s.owner.priority=F15_MANEUVER_OCCUPIED; event=F15_READ_YIELD; break;
        case 6: s.owner.waze_guiding=0; break;
        case 7: s.owner.permitted=0; break;
        case 8: s.owner.priority=0; break;
        case 9: s.owner.route_ms=base-1; break;
        case 10: s.owner.route_ms=base+1; break;
        case 11: s.owner.priority_ms=base+1; break;
        case 12: s.owner.route_ms=base+41; break;
        case 13: ++s.owner.priority_ms; break;
        case 14: s.step=0; break;
        case 15: break;
        case 16: s.owner.permitted=2; break;
        }
        const auto *permit=i==15 ? nullptr : &s;
        if (!side) empty(f15_display_offer(&consumer,base+40,permit,&producer,&ticket),event);
        else if (side==1) empty(f15_display_take(&consumer,base+40,permit,ticket),event);
        else empty(f15_display_tick(&consumer,base+40,permit),event);
        cleared();
        empty(f15_display_tick(&consumer,base+41,&s),F15_READ_CLOSED);
    }
    // Timeouts, wrong order and regressing step or clock.
    visible();
    auto status=current(base+40);
    empty(f15_display_tick(&consumer,base+1239,&status),F15_READ_REVOKED);
    visible();
    empty(f15_display_tick(&consumer,base+29,&status),F15_READ_INVALID);
    visible();
    auto future=current(base+39,2);
    empty(f15_display_tick(&consumer,base+39,&future),F15_READ_CLEAR);
    empty(f15_display_tick(&consumer,base+40,&status),F15_READ_REVOKED);

    for (int i=0;i<4;++i) {
        queued();
        auto at=current(base+50);
        if (!i) ++ticket.destination;
        if (i==1) --ticket.route_ms;
        if (i==2) at.owner.route_ms=base+24;
        if (i==3) --at.owner.priority_ms;
        empty(f15_display_take(&consumer,base+50,&at,ticket),F15_READ_REVOKED);
        cleared();
    }
    // An older completion cannot take the newer slot on the same display.
    queued();
    auto old=ticket;
    submit(base+30);
    empty(f15_display_take(&consumer,base+40,&status,old),F15_READ_REVOKED);
    cleared();
}

static void malformed() {
    auto s=current(base+100);
    assert(!f15_display_open(nullptr,base,1,2,3));
    assert(!f15_display_open(&consumer,0,1,2,3));
    assert(!f15_display_open(&consumer,base,0,2,3));
    assert(!f15_display_open(&consumer,base,1,0,3));
    assert(!f15_display_open(&consumer,base,1,2,0));
    empty(f15_display_stop(nullptr,0),F15_READ_CLOSED);
    empty(f15_display_stop(&consumer,0),F15_READ_CLOSED);
    empty(f15_display_tick(nullptr,base,&s),F15_READ_CLOSED);
    begin();
    empty(f15_display_stop(&consumer,0),F15_READ_INVALID);
    begin();
    empty(f15_display_stop(&consumer,F15_READ_INVALID),F15_READ_INVALID);
    begin();
    empty(f15_display_offer(&consumer,base+100,&s,&producer,nullptr),F15_READ_INVALID);
    for (unsigned i=0;i<11;++i) {
        queued();
        post(base+60);
        switch (i) {
        case 0: ++producer.card.session; break;
        case 1: ++producer.generation; break;
        case 2: --producer.opened_ms; break;
        case 3: ++producer.step; break;
        case 4: producer.route_ms=base+100; break;
        case 5: ++producer.card.route_ms; break;
        case 6: producer.card.clock_ms=base+101; break;
        case 7: producer.card.route_ms=base+20; break;
        case 8: break;
        case 9: producer.card.deadline_ms=base+100; break;
        case 10: ++producer.card.deadline_ms; break;
        }
        empty(f15_display_offer(&consumer,base+100,&s,i==8?nullptr:&producer,&ticket),
              i<9 ? F15_READ_REVOKED : F15_READ_INVALID);
        assert(!ticket.route_ms && !ticket.destination);
        cleared();
    }
}

static f15_owner pair;
static f15_owner_ticket token;

static void retired(f15_provider_result r,unsigned reason) {
    empty(r,reason);
    static const f15_owner zero={};
    assert(!std::memcmp(&pair,&zero,sizeof pair));
}

static f15_maneuver_sample report(uint64_t at,unsigned step=1) {
    return {{101,8,at,at+2,1,1,F15_MANEUVER_AVAILABLE},
            at+1,step,F15_MANEUVER_UTURN_LEFT,120};
}

static void display_restart() {
    // Recycle destination and sample time to isolate the connection and
    // route identities. A late completion must not consume the new slot.
    for (unsigned change=1;change<=3;++change) {
        queued();
        const auto late=ticket;
        empty(f15_display_stop(&consumer,F15_READ_EOF),F15_READ_EOF);
        empty(f15_maneuver_stop(&producer,F15_READ_EOF),F15_READ_EOF);
        auto s=current(base+30);
        const auto session=s.owner.session+(change&1);
        const auto generation=s.owner.generation+(change&2);
        assert(f15_display_open(&consumer,base,session,generation,epoch));
        assert(f15_maneuver_open(&producer,base,session,generation));
        for (unsigned delta:{10u,20u}) {
            auto f=report(base+delta);
            auto d=current(base+delta+4);
            f.status.session=d.owner.session=session;
            f.status.generation=d.owner.generation=generation;
            f.direction=F15_MANEUVER_UTURN_RIGHT;
            auto r=f15_maneuver_push(&producer,base+delta+3,&f);
            assert(!f15_read_terminal(r.display.event));
            r=f15_display_offer(&consumer,base+delta+4,&d,&producer,&ticket);
            assert(!f15_read_terminal(r.display.event) && !r.display.bgra);
        }
        assert(ticket.destination==late.destination && ticket.route_ms==late.route_ms);
        assert(ticket.session==session && ticket.generation==generation);
        s.owner.session=session;
        s.owner.generation=generation;
        empty(f15_display_take(&consumer,base+30,&s,late),F15_READ_REVOKED);
        cleared();
        empty(f15_maneuver_stop(&producer,F15_READ_REVOKED),F15_READ_REVOKED);
    }
}

static f15_provider_result send(uint64_t at,unsigned step=1) {
    auto sample=report(at,step);
    auto status=current(at+4,step);
    sample.status.session=status.owner.session=pair.consumer.session;
    sample.status.generation=status.owner.generation=pair.consumer.generation;
    auto r=f15_owner_push(&pair,at+4,&sample,&status,&token);
    assert(!r.display.bgra && !r.length && !r.output);
    return r;
}

static void first(uint64_t at,unsigned step=1) {
    auto r=send(at,step);
    assert(r.display.event==F15_READ_CLEAR && r.display.clear && !r.display.expires_ms);
    assert(r.wake_ms==at+1200 && !token.session && !token.generation);
    assert(!token.display.destination && !token.display.route_ms);
}

static void prepare(bool displayed,uint64_t session=101,uint64_t generation=8) {
    assert(f15_owner_open(&pair,base,session,generation,epoch));
    first(base+10);
    auto waiting=send(base+20);
    assert(waiting.display.event==F15_READ_NONE && !waiting.display.clear);
    assert(!waiting.display.expires_ms && waiting.wake_ms==due);
    assert(token.session==session && token.generation==generation);
    assert(token.display.destination==epoch && token.display.route_ms==base+20);
    if (displayed) {
        auto s=current(base+30);
        auto r=f15_owner_take(&pair,base+30,&s,token);
        assert(r.display.event==F15_READ_BITMAP && r.display.bgra==pair.consumer.surface);
        assert(!r.display.clear && r.display.expires_ms==due && r.wake_ms==due);
        assert(!std::memcmp(r.display.bgra,pair.producer.card.surface,F15_READ_BYTES));
    }
}

static void late_destination_change() {
    // Keep a valid display busy well past startup. No expiry or change
    // of route can explain a withdrawal when the monitor changes below.
    enum Operation { Push, Tick, Take };
    enum Monitor { Unchanged, Replaced, Unknown, Denied };
    for (auto op:{Push,Tick,Take}) for (auto monitor:{Unchanged,Replaced,Unknown,Denied}) {
        prepare(true);
        static uint8_t expected[F15_READ_BYTES];
        std::memcpy(expected,pair.consumer.surface,sizeof expected);
        assert(std::any_of(expected,expected+sizeof expected,[](uint8_t v){return v!=0;}));
        for (unsigned dt=500;dt<=20500;dt+=500) {
            const auto at=base+dt;
            auto r=send(at);
            assert(r.display.event==F15_READ_NONE && !r.display.clear && r.wake_ms>at+4);
            auto s=current(at+10);
            r=f15_owner_take(&pair,at+10,&s,token);
            assert(r.display.event==F15_READ_BITMAP && r.display.bgra && !r.display.clear);
            assert(r.display.expires_ms==at+1200 && r.wake_ms==at+1200);
        }
        auto r=send(base+20800);
        assert(r.display.event==F15_READ_NONE && !r.display.clear && r.wake_ms==base+21700);
        assert(pair.consumer.visible_until==base+21700 && pair.consumer.queued_until==base+22000);
        const auto late=token;
        const auto now=base+21000;
        auto status=current(now);
        if (monitor==Replaced) status.destination=epoch+1;
        if (monitor==Unknown) status.destination=0;
        if (monitor==Denied) status.owner.permitted=0;

        auto offered=late; // A rejected push must also erase the caller's old ticket.
        if (op==Push) {
            auto incoming=report(now-4);
            r=f15_owner_push(&pair,now,&incoming,&status,&offered);
        } else if (op==Tick) r=f15_owner_tick(&pair,now,&status);
        else r=f15_owner_take(&pair,now,&status,late);

        auto back=current(now+10);
        if (monitor!=Unchanged) {
            retired(r,F15_READ_REVOKED);
            if (op==Push) {
                assert(!offered.session && !offered.generation);
                assert(!offered.display.destination && !offered.display.route_ms);
            }
            retired(f15_owner_take(&pair,now+10,&back,late),F15_READ_CLOSED);
            continue;
        }
        // A fresh push supersedes the queued ticket. Tick and take keep it.
        if (op!=Take) {
            assert(r.display.event==F15_READ_NONE && !r.display.clear && !r.display.bgra);
            assert(r.wake_ms==base+21700);
            r=f15_owner_take(&pair,now+10,&back,offered);
        }
        assert(r.display.event==F15_READ_BITMAP && r.display.bgra && !r.display.clear);
        assert(r.display.bgra==pair.consumer.surface);
        assert(!std::memcmp(r.display.bgra,expected,sizeof expected));
        assert(r.display.expires_ms==(op==Push ? now-4+1200 : base+22000));
        assert(r.wake_ms==r.display.expires_ms);
        retired(f15_owner_stop(&pair,F15_READ_END),F15_READ_END);
    }
    std::puts("Late display change passed. 9 revocations and 3 controls with visible and queued cues.");
}

static void paired_stop() {
    for (bool displayed:{false,true}) {
        // An observed end must not wait for a timer, even while queued.
        for (unsigned reason=F15_READ_END;reason<=F15_READ_INVALID;++reason) {
            prepare(displayed);
            retired(f15_owner_stop(&pair,reason),reason);
            auto s=current(base+40);
            retired(f15_owner_take(&pair,base+40,&s,token),F15_READ_CLOSED);
            retired(f15_owner_tick(&pair,base+40,&s),F15_READ_CLOSED);
        }
        for (unsigned i=0;i<10;++i) {
            prepare(displayed);
            auto sample=report(base+40);
            auto s=current(base+44);
            unsigned reason=F15_READ_REVOKED;
            switch (i) {
            case 0: sample.status.waze_guiding=0; break;
            case 1: sample.status.priority=F15_MANEUVER_BMW; reason=F15_READ_FACTORY; break;
            case 2: sample.status.priority=F15_MANEUVER_WARNING; reason=F15_READ_YIELD; break;
            case 3: sample.status.route_ms=base+21; break; // predates the independent monitor
            case 4: ++s.step; break;
            case 5: --s.owner.priority_ms; break;
            case 6: s.owner.permitted=0; break;
            case 7: break;
            case 8: reason=F15_READ_INVALID; break;
            case 9: reason=F15_READ_INVALID; break;
            }
            retired(f15_owner_push(&pair,base+44,i==8?nullptr:&sample,i==7?nullptr:&s,
                                   i==9?nullptr:&token),reason);
            if (i!=9) assert(!token.session && !token.display.destination);
        }
        const unsigned losses[]={F15_MANEUVER_BMW,F15_MANEUVER_WARNING,F15_MANEUVER_OCCUPIED,0};
        for (unsigned loss:losses) {
            prepare(displayed);
            auto s=current(base+40);
            s.owner.priority=loss;
            const unsigned reason=!loss ? F15_READ_REVOKED :
                loss==F15_MANEUVER_BMW ? F15_READ_FACTORY : F15_READ_YIELD;
            retired(f15_owner_tick(&pair,base+40,&s),reason);
        }
    }
}

static void paired_step_clocks() {
    // At one monitor timestamp the source may be much older than its
    // priority observation. A step change cannot reopen that time range.
    for (unsigned i=0;i<5;++i) {
        assert(f15_owner_open(&pair,base,101,8,epoch));
        auto a=report(base+10);
        a.observed_ms=base+40;
        a.status.priority_ms=base+50;
        auto s=current(base+50);
        s.owner.route_ms=base+10;
        auto r=f15_owner_push(&pair,base+50,&a,&s,&token);
        assert(r.display.clear && r.wake_ms==base+1210 && !token.session);
        s.step=2;
        empty(f15_owner_tick(&pair,base+50,&s),F15_READ_CLEAR);
        assert(!pair.producer.card.direction && !pair.producer.card.deadline_ms);
        assert(pair.producer.card.route_ms==base+10 && pair.producer.card.captured_ms==base+40);
        assert(pair.producer.used_priority_ms==base+50 && pair.producer.step==2);
        auto b=report(base+12,2);
        b.observed_ms=base+41;
        b.status.priority_ms=base+52;
        s=current(base+53,2);
        switch (i) {
        case 0: b.status.route_ms=base+10; break;
        case 1: b.observed_ms=base+15; break;
        case 2: b.observed_ms=base+40; break;
        case 3: b.status.priority_ms=base+50; break;
        case 4: b.step=1; break;
        }
        retired(f15_owner_push(&pair,base+53,&b,&s,&token),F15_READ_INVALID);
        assert(!token.session && !token.display.destination);
    }
}

static void paired_lifetime() {
    for (bool displayed:{false,true}) {
        prepare(displayed);
        auto s=current(due-1);
        auto r=f15_owner_tick(&pair,due-1,&s);
        assert(r.wake_ms==due && r.display.expires_ms==(displayed ? due : 0));
        assert(!r.display.bgra && !r.display.clear);
        empty(f15_owner_tick(&pair,due,&s),F15_READ_EXPIRED);
        retired(f15_owner_take(&pair,due,&s,token),F15_READ_REVOKED);

        prepare(displayed);
        auto next=current(base+40,2);
        empty(f15_owner_tick(&pair,base+40,&next),F15_READ_CLEAR);
        for (auto v:pair.producer.card.surface) assert(!v);
        for (auto v:pair.consumer.surface) assert(!v);
        first(base+50,2);
        assert(send(base+60,2).wake_ms==due+40);
        next=current(base+70,2);
        auto shown=f15_owner_take(&pair,base+70,&next,token);
        assert(shown.display.bgra && shown.display.expires_ms==due+40);
        retired(f15_owner_stop(&pair,F15_READ_END),F15_READ_END);
    }

    // The monitor can change steps even before a first sample arrives.
    assert(f15_owner_open(&pair,base,101,8,epoch));
    auto s=current(base+4);
    assert(f15_owner_tick(&pair,base+4,&s).display.event==F15_READ_NONE);
    s=current(base+6,2);
    empty(f15_owner_tick(&pair,base+6,&s),F15_READ_CLEAR);
    first(base+10,2);
    s=current(base+16,3);
    empty(f15_owner_tick(&pair,base+16,&s),F15_READ_CLEAR);
    first(base+20,3);
    s=current(due,3);
    empty(f15_owner_tick(&pair,due,&s),F15_READ_EXPIRED);
    retired(f15_owner_stop(&pair,F15_READ_END),F15_READ_END);

    prepare(true);
    auto update=send(base+80);
    assert(update.wake_ms==due && update.display.expires_ms==due);
    s=current(due);
    auto swap=f15_owner_take(&pair,due,&s,token);
    assert(swap.display.bgra && swap.display.clear && swap.display.expires_ms==due+60);
    retired(f15_owner_take(&pair,due,&s,token),F15_READ_REVOKED);
}

static void paired_rejections() {
    assert(!f15_owner_open(nullptr,base,101,8,epoch));
    assert(!f15_owner_open(&pair,base,101,8,0));
    assert(!f15_owner_open(&pair,UINT64_MAX,101,8,epoch));
    retired(f15_owner_stop(nullptr,F15_READ_END),F15_READ_CLOSED);
    retired(f15_owner_push(nullptr,base,nullptr,nullptr,&token),F15_READ_CLOSED);
    retired(f15_owner_tick(nullptr,base,nullptr),F15_READ_CLOSED);
    retired(f15_owner_take(nullptr,base,nullptr,token),F15_READ_CLOSED);

    // Nothing seen at enqueue authorizes a later presentation by itself.
    for (int i=0;i<8;++i) {
        prepare(false);
        const uint64_t now=i==7 ? due : base+30;
        auto s=current(now);
        unsigned reason=F15_READ_REVOKED;
        switch (i) {
        case 0: s.owner.route_ms=base+24; break; // coincides with enqueue
        case 1: --s.owner.priority_ms; break;
        case 2: ++s.step; break;
        case 3: s.owner.waze_guiding=0; break;
        case 4: s.owner.priority=F15_MANEUVER_BMW; reason=F15_READ_FACTORY; break;
        case 5: s.owner.priority=F15_MANEUVER_WARNING; reason=F15_READ_YIELD; break;
        case 6: ++token.display.route_ms; break;
        case 7: break; // expires exactly as the callback arrives
        }
        retired(f15_owner_take(&pair,now,&s,token),reason);
    }

    // Recycle both the destination and original timestamp. Only the new
    // session or route ID distinguishes a late callback from a valid one.
    for (bool reconnect:{false,true}) {
        prepare(false);
        auto late=token;
        retired(f15_owner_stop(&pair,F15_READ_EOF),F15_READ_EOF);
        prepare(false,reconnect?102:101,reconnect?8:9);
        auto s=current(base+30);
        s.owner.session=token.session;
        s.owner.generation=token.generation;
        assert(token.display.destination==late.display.destination &&
               token.display.route_ms==late.display.route_ms);
        retired(f15_owner_take(&pair,base+30,&s,late),F15_READ_REVOKED);
    }

    // Deliberately break private endpoint state before a delivery. Even a
    // valid ticket and current display status cannot authorize this image.
    for (int i=0;i<6;++i) {
        prepare(false);
        auto &p=pair.producer;
        switch (i) {
        case 0: p.card.showing=0; break;
        case 1: ++p.step; break;
        case 2: ++p.card.route_ms; break;
        case 3: ++p.card.deadline_ms; break;
        case 4: ++p.generation; break;
        case 5: pair.consumer.destination=0; break;
        }
        auto s=current(base+40);
        retired(f15_owner_take(&pair,base+40,&s,token),i==5?F15_READ_CLOSED:F15_READ_REVOKED);
    }
}

static void early_retirement() {
    queued();
    auto status=current(base+30);
    auto result=f15_display_take(&consumer,base+30,&status,ticket);
    assert(!f15_display_retire_at(nullptr,base+30,50));
    assert(!f15_display_retire_at(&result,0,50));
    assert(!f15_display_retire_at(&result,base+30,0));
    assert(!f15_display_retire_at(&result,base+19,50));
    assert(f15_display_retire_at(&result,base+30,50)==due-50);
    assert(f15_display_retire_at(&result,due-51,50)==due-50);
    assert(!f15_display_retire_at(&result,due-50,50));
    assert(!f15_display_retire_at(&result,due-1,50));
    assert(!f15_display_retire_at(&result,due,50));
    assert(!f15_display_retire_at(&result,due+1,50));
    assert(!f15_display_retire_at(&result,base+30,UINT32_MAX));
    assert(result.wake_ms==due && result.display.expires_ms==due);
    for (unsigned i=0;i<6;++i) {
        auto bad=result;
        switch (i) {
        case 0: bad.display.event=F15_READ_NONE; break;
        case 1: bad.display.bgra=nullptr; break;
        case 2: ++bad.display.consumed; break;
        case 3: ++bad.length; break;
        case 4: bad.output=bad.display.bgra; break;
        case 5: --bad.wake_ms; break;
        }
        assert(!f15_display_retire_at(&bad,base+30,50));
    }
    result.wake_ms=result.display.expires_ms=UINT64_MAX;
    assert(f15_display_retire_at(&result,UINT64_MAX-2,1)==UINT64_MAX-1);
    assert(!f15_display_retire_at(&result,UINT64_MAX-1,1));
    f15_display_stop(&consumer,F15_READ_END);
    f15_maneuver_stop(&producer,F15_READ_END);
}

static void run() {
    lifetime();
    vetoes();
    malformed();
    display_restart();
    late_destination_change();
    paired_stop();
    paired_step_clocks();
    paired_lifetime();
    paired_rejections();
    early_retirement();
    std::puts("Display handoff passed. 51 priority and ownership losses, stalled producer, queue and expiry.");
    std::puts("Paired owner passed stop at both stages, original deadlines, step changes and stale tickets.");
}
} // namespace delivery_test
