#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/utils/cocos.hpp>
#include <deque>
#include <chrono>

using namespace geode::prelude;

namespace {
    constexpr int JUMP_BUTTON = 1;
    constexpr auto RESTART_TAP_WINDOW = std::chrono::milliseconds(900);

    struct DelayedInput {
        bool player1;
        bool down;
        int ticksLeft;
    };

    // Global so the toggle survives the PlayLayer being recreated by restart.
    bool g_macroEnabled = false;
    int g_restartTapCount = 0;
    std::chrono::steady_clock::time_point g_lastRestartTap{};

    void registerRestartTap() {
        auto now = std::chrono::steady_clock::now();

        if (g_restartTapCount == 0 || now - g_lastRestartTap > RESTART_TAP_WINDOW) {
            g_restartTapCount = 1;
        } else {
            ++g_restartTapCount;
        }

        g_lastRestartTap = now;

        if (g_restartTapCount >= 3) {
            g_macroEnabled = !g_macroEnabled;
            g_restartTapCount = 0;
            log::info("Adaptive Input Buffer macro toggled {}", g_macroEnabled ? "on" : "off");
        }
    }

    CCNode* findRestartSpriteRecursive(CCNode* node) {
        if (!node) return nullptr;

        // PauseLayer stores its buttons inside nested menus, so search each
        // subtree rather than only the PauseLayer's immediate children.
        if (auto* found = getChildBySpriteFrameName(node, "GJ_replayBtn_001.png")) {
            return found;
        }

        auto* children = node->getChildren();
        if (!children) return nullptr;

        for (unsigned int i = 0; i < children->count(); ++i) {
            auto* child = dynamic_cast<CCNode*>(children->objectAtIndex(i));
            if (auto* found = findRestartSpriteRecursive(child)) {
                return found;
            }
        }
        return nullptr;
    }

    void addMacroIndicator(PauseLayer* layer) {
        auto* restartSprite = findRestartSpriteRecursive(layer);
        if (!restartSprite) {
            log::warn("Restart sprite not found in pause menu; macro indicator skipped");
            return;
        }

        auto* dot = CCLabelBMFont::create("o", "bigFont.fnt");
        if (!dot) {
            log::warn("Could not create macro indicator label");
            return;
        }

        dot->setScale(0.38f);
        dot->setColor(g_macroEnabled ? ccBLUE : ccGRAY);
        dot->setOpacity(255);
        dot->setPosition({
            restartSprite->getContentSize().width * 0.82f,
            restartSprite->getContentSize().height * 0.82f
        });
        dot->setZOrder(1000);
        restartSprite->addChild(dot, 1000);
        log::info("Adaptive Input Buffer indicator attached to restart sprite");
    }
}

class $modify(AdaptiveInputBufferPauseLayer, PauseLayer) {
    struct Fields {
        CCObject* pendingRestartSender = nullptr;
    };

    void customSetup() {
        PauseLayer::customSetup();
        addMacroIndicator(this);
    }

    static constexpr int RESTART_ACTION_TAG = 0xA1B2;

    void finishPendingRestart() {
        if (g_restartTapCount >= 3) {
            g_macroEnabled = !g_macroEnabled;
            log::info("Adaptive Input Buffer macro toggled {}", g_macroEnabled ? "on" : "off");
        }

        g_restartTapCount = 0;
        g_lastRestartTap = {};

        // Reset the active PlayLayer directly. The delayed call to the
        // original PauseLayer callback was not reliably restarting on Android.
        if (auto* playLayer = PlayLayer::get()) {
            playLayer->resetLevel();
        }
        this->removeFromParentAndCleanup(true);
    }

    void onRestart(CCObject* sender) {
        auto now = std::chrono::steady_clock::now();

        if (g_restartTapCount == 0 || now - g_lastRestartTap > RESTART_TAP_WINDOW) {
            g_restartTapCount = 1;
        } else {
            ++g_restartTapCount;
        }

        g_lastRestartTap = now;
        m_fields.self()->pendingRestartSender = sender;

        // Restart once after the user has had time to complete the triple-tap.
        // Restarting immediately would destroy the pause menu after the first tap.
        this->stopActionByTag(RESTART_ACTION_TAG);
        auto* sequence = CCSequence::create(
            CCDelayTime::create(0.9f),
            CCCallFunc::create(this, callfunc_selector(AdaptiveInputBufferPauseLayer::finishPendingRestart)),
            nullptr
        );
        sequence->setTag(RESTART_ACTION_TAG);
        this->runAction(sequence);
    }
};

class $modify(AdaptiveInputBufferLayer, GJBaseGameLayer) {
    struct Fields {
        std::deque<DelayedInput> queuedInputs;
        bool replaying = false;
        int lastAttempts = -1;
    };

    bool isMacroActive() const {
        return Mod::get()->getSettingValue<bool>("enabled") && g_macroEnabled;
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto* fields = m_fields.self();

        if (fields->replaying || button != JUMP_BUTTON || !isMacroActive()) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }

        auto delayFrames = Mod::get()->getSettingValue<int64_t>("delay-frames");
        auto delayTicks = static_cast<int>(delayFrames * 4);

        if (delayTicks <= 0) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }

        // Delay presses and releases equally, preserving tap/hold duration.
        // The queue is capped to prevent runaway growth if input is spammed.
        if (fields->queuedInputs.size() < 256) {
            fields->queuedInputs.push_back({isPlayer1, down, delayTicks});
        }
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        auto* fields = m_fields.self();

        if (fields->lastAttempts != m_attempts) {
            fields->queuedInputs.clear();
            fields->lastAttempts = m_attempts;
        }

        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);

        if (isHalfTick) {
            return;
        }

        if (!isMacroActive()) {
            fields->queuedInputs.clear();
            return;
        }

        for (auto it = fields->queuedInputs.begin(); it != fields->queuedInputs.end();) {
            if (--it->ticksLeft <= 0) {
                auto event = *it;
                it = fields->queuedInputs.erase(it);

                fields->replaying = true;
                GJBaseGameLayer::handleButton(event.down, JUMP_BUTTON, event.player1);
                fields->replaying = false;
            } else {
                ++it;
            }
        }
    }
};

$on_mod(Loaded) {
    log::info("Adaptive Input Buffer loaded");
}
