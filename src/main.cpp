#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <deque>

using namespace geode::prelude;

namespace {
    constexpr int JUMP_BUTTON = 1;
    // Geometry Dash advances its physics simulation at 240 ticks per second.
    // One nominal 60 Hz frame therefore corresponds to four physics ticks.

    struct BufferedJump {
        bool player1;
        int ticksLeft;
        bool released;
    };
}

class $modify(AdaptiveInputBufferLayer, GJBaseGameLayer) {
    struct Fields {
        std::deque<BufferedJump> queuedJumps;
        bool replaying = false;
    };

    bool isBufferActive() const {
        if (!Mod::get()->getSettingValue<bool>("enabled")) {
            return false;
        }

        auto const threshold = Mod::get()->getSettingValue<int64_t>("activation-attempts");
        return m_attempts >= threshold;
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto* fields = m_fields.self();

        if (fields->replaying || button != JUMP_BUTTON || !isBufferActive()) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }

        auto* player = isPlayer1 ? m_player1 : m_player2;
        if (!player || player->m_isDart || player->m_isOnGround) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }

        auto pending = fields->queuedJumps.end();
        for (auto it = fields->queuedJumps.begin(); it != fields->queuedJumps.end(); ++it) {
            if (it->player1 == isPlayer1) {
                pending = it;
                break;
            }
        }

        // Preserve a release that arrives before the queued jump can be applied.
        if (!down && pending != fields->queuedJumps.end()) {
            pending->released = true;
            return;
        }

        if (down) {
            if (pending == fields->queuedJumps.end()) {
                auto frames = Mod::get()->getSettingValue<int64_t>("buffer-frames");
                fields->queuedJumps.push_back({
                    isPlayer1,
                    static_cast<int>(frames * 4),
                    false
                });
            }
            return;
        }

        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        auto* fields = m_fields.self();

        if (isBufferActive()) {
            for (auto it = fields->queuedJumps.begin(); it != fields->queuedJumps.end();) {
                auto* player = it->player1 ? m_player1 : m_player2;

                if (!player) {
                    it = fields->queuedJumps.erase(it);
                    continue;
                }

                if (player->m_isOnGround && !player->m_isDart) {
                    auto const player1 = it->player1;
                    auto const released = it->released;

                    fields->replaying = true;
                    GJBaseGameLayer::handleButton(true, JUMP_BUTTON, player1);
                    if (released) {
                        GJBaseGameLayer::handleButton(false, JUMP_BUTTON, player1);
                    }
                    fields->replaying = false;

                    it = fields->queuedJumps.erase(it);
                    continue;
                }

                if (--it->ticksLeft <= 0) {
                    it = fields->queuedJumps.erase(it);
                } else {
                    ++it;
                }
            }
        } else {
            fields->queuedJumps.clear();
        }

        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }

    void resetLevel() {
        m_fields->queuedJumps.clear();
        GJBaseGameLayer::resetLevel();
    }
};

$on_mod(Loaded) {
    log::info("Adaptive Input Buffer loaded");
}
