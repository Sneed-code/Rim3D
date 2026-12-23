#include "ColonySim/PlantTouch.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kTouchFollow = 0.13f;      // seconds the parting lags behind the body, so plants close behind it
constexpr float kTouchIn = 0.12f;          // seconds a body's touch takes to show, and to let go
constexpr float kTouchOut = 0.45f;
constexpr float kTouchJump = 3.0f;         // metres in one frame: it was moved, not walking
constexpr float kTouchBlastSeconds = 2.6f;
constexpr float kTouchChopSeconds = 1.3f;
constexpr size_t kTouchKeepForBlasts = 3;  // slots bodies never fill

float touchFollow(float seconds, float constant) { return 1.0f - std::exp(-seconds / constant); }

}  // namespace

PlantTouch::Slot* PlantTouch::freeSlot(Kind kind, float x, float y) {
    for (Slot& s : slots_) {
        if (s.kind == Kind::None) return &s;
    }
    // None free: the furthest, faintest chop or blast gives way to a nearer one.
    const float mine = std::hypot(x - cameraX_, y - cameraY_);
    Slot* worst = nullptr;
    float most = mine;
    for (Slot& s : slots_) {
        const float away = std::hypot(s.x - cameraX_, s.y - cameraY_);
        if (s.kind != Kind::Body && s.kind != Kind::Blast && kind != Kind::Body && away > most) {
            worst = &s;
            most = away;
        }
    }
    return worst;
}

void PlantTouch::blast(float x, float y, float z, float radius) {
    Slot* s = freeSlot(Kind::Blast, x, y);
    if (s == nullptr) return;
    *s = Slot{};
    s->kind = Kind::Blast;
    s->x = x;
    s->y = y;
    s->z = z;
    s->radius = std::clamp(6.0f + radius * 3.5f, 6.0f, 45.0f);
    s->strength = std::clamp(0.6f + radius * 0.12f, 0.6f, 1.6f);
}

void PlantTouch::chop(float x, float y, float z, float dx, float dy, float strength) {
    // The next blow on the same tree takes over the last one's slot.
    Slot* s = nullptr;
    for (Slot& have : slots_) {
        if (have.kind == Kind::Chop && std::hypot(have.x - x, have.y - y) < 0.4f) s = &have;
    }
    if (s == nullptr) s = freeSlot(Kind::Chop, x, y);
    if (s == nullptr) return;
    const float length = std::max(0.001f, std::hypot(dx, dy));
    *s = Slot{};
    s->kind = Kind::Chop;
    s->x = x;
    s->y = y;
    s->z = z;
    s->radius = 0.7f;
    s->dx = dx / length;
    s->dy = dy / length;
    s->strength = std::clamp(strength, 0.0f, 1.0f);
}

void PlantTouch::update(const std::vector<PlantToucher>& bodies, float cameraX, float cameraY, float seconds) {
    cameraX_ = cameraX;
    cameraY_ = cameraY;
    seconds = std::clamp(seconds, 0.0f, 0.25f);
    if (seconds > 0.0f) {
        size_t busy = 0;
        for (Slot& s : slots_) {
            s.wanted = false;
            if (s.kind == Kind::Blast || s.kind == Kind::Chop) ++busy;
        }
        // The nearest bodies to the camera; one that has a slot keeps it against one hardly nearer.
        struct Near {
            const PlantToucher* body;
            float away;
        };
        std::vector<Near> close;
        close.reserve(bodies.size());
        for (const PlantToucher& b : bodies) {
            float away = std::hypot(b.x - cameraX, b.y - cameraY);
            for (const Slot& s : slots_) {
                if (s.kind == Kind::Body && s.id == b.id) away -= 2.0f;
            }
            close.push_back(Near{&b, away});
        }
        const size_t room = std::min(close.size(), kSlots - std::max(busy, kTouchKeepForBlasts));
        std::partial_sort(close.begin(), close.begin() + static_cast<std::ptrdiff_t>(room), close.end(), [](const Near& a, const Near& b) {
            return a.away != b.away ? a.away < b.away : a.body->id < b.body->id;
        });
        close.resize(room);
        for (const Near& n : close) {
            const PlantToucher& b = *n.body;
            Slot* mine = nullptr;
            for (Slot& s : slots_) {
                if (s.kind == Kind::Body && s.id == b.id) mine = &s;
            }
            if (mine != nullptr && std::hypot(mine->x - b.x, mine->y - b.y) > kTouchJump) *mine = Slot{};
            if (mine == nullptr || mine->kind == Kind::None) {
                if (mine == nullptr) {
                    for (Slot& s : slots_) {
                        if (s.kind == Kind::None) {
                            mine = &s;
                            break;
                        }
                    }
                }
                if (mine == nullptr) continue;  // it comes in as soon as one has let go
                *mine = Slot{};
                mine->kind = Kind::Body;
                mine->id = b.id;
                mine->x = b.x;
                mine->y = b.y;
            }
            const float follow = touchFollow(seconds, kTouchFollow);
            mine->x += (b.x - mine->x) * follow;
            mine->y += (b.y - mine->y) * follow;
            mine->z = b.z;
            mine->radius = b.radius;
            mine->height = b.height;
            mine->wanted = true;
        }
        for (Slot& s : slots_) {
            if (s.kind == Kind::None) continue;
            s.age += seconds;
            if (s.kind == Kind::Body) {
                s.show += ((s.wanted ? 1.0f : 0.0f) - s.show) * touchFollow(seconds, s.wanted ? kTouchIn : kTouchOut);
                if (!s.wanted && s.show < 0.01f) s = Slot{};
            } else if (s.age > (s.kind == Kind::Blast ? kTouchBlastSeconds : kTouchChopSeconds)) {
                s = Slot{};
            }
        }
    }
    used_ = 0;
    for (size_t i = 0; i < kSlots; ++i) {
        const Slot& s = slots_[i];
        PlantTouchOut o;
        if (s.kind != Kind::None) {
            used_ = static_cast<int>(i) + 1;
            o.x = s.x;
            o.y = s.y;
            o.z = s.z;
            o.radius = s.radius;
            o.height = s.height;
            if (s.kind == Kind::Body) {
                o.push = s.show;
            } else if (s.kind == Kind::Blast) {
                // Flung out in a tenth of a second, then swinging back past upright and to rest; nought at the end.
                const float rise = std::min(1.0f, s.age / 0.1f);
                const float end = std::clamp((kTouchBlastSeconds - s.age) / 0.5f, 0.0f, 1.0f);
                o.whip = s.strength * rise * end * std::exp(-s.age * 1.9f) * std::cos(std::max(0.0f, s.age - 0.1f) * 6.5f);
            } else {
                const float end = std::clamp((kTouchChopSeconds - s.age) / 0.3f, 0.0f, 1.0f);
                const float swing = s.strength * end * std::exp(-s.age * 3.4f) * std::sin(s.age * 21.0f);
                o.shakeX = s.dx * swing;
                o.shakeY = s.dy * swing;
            }
        }
        out_[i] = o;
    }
}

}  // namespace colony
