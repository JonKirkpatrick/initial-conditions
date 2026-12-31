/**
 * @file Scene.h
 * @brief Abstract base class defining the lifecycle, state, and input dispatch interface for all game scenes.
 * 
 * Provides foundational infrastructure for scene management, including frame-based simulation, 
 * entity component lifecycle tracking, input action mapping (`registerAction`), pausing, and window dimension queries.
 */

#pragma once

#include "core/Bindings.h"
#include "core/Action.hpp"
#include "core/InputBindings.h"
#include "ecs/EntityManager.hpp"
#include "ui/HUD.h"

#include <map>
#include <memory>
#include <string>

class GameEngine;
           
/**
 * @brief Abstract parent class representing a self-contained game state or screen (e.g., menus, gameplay levels).
 */
class Scene
{

protected: 
    
    GameEngine&     m_game;           ///< Reference to the host `GameEngine` driving execution.
    EntityManager   m_entityManager;  ///< Primary entity manager housing scene entities and components.
    std::map<Input, std::string> m_actions; ///< What keys and buttons do in this scene.
    bool            m_paused = false; ///< Pause state flag; halts frame logic updates when `true`.
    bool            m_hasEnded = false; ///< Termination flag indicating the scene should be popped or transitioned.
    size_t          m_currentFrame = 0; ///< Cumulative count of simulated frames elapsed in this scene.

    /** @brief Pure virtual method invoked when the scene is requested to end/terminate. */
    virtual void onEnd() = 0;

    /**
     * @brief Toggles or sets the scene pause state.
     * @param paused `true` to suspend scene frame updates, `false` to resume.
     */
    void setPaused(bool paused);
           
public:
           
    /**
     * @brief Constructs `Scene` attached to the owning `GameEngine`.
     * @param gameEngine Reference to the parent `GameEngine`.
     */
    Scene(GameEngine& gameEngine);

    /** @brief Virtual destructor ensuring proper cleanup of derived scene resources. */
    virtual ~Scene() = default;

    /** @brief Pure virtual frame update function evaluating scene logic, physics, and state updates. */
    virtual void update() = 0;

    /**
     * @brief Pure virtual handler for processing dispatched named actions.
     * @param action Active input action event payload to execute.
     */
    virtual void sDoAction(const Action & action) = 0;

    /** @brief Pure virtual method responsible for issuing draw calls for the scene. */
    virtual void sRender() = 0;

    /** @brief Pure virtual callback invoked when the scene gains active focus. */
    virtual void onEnter() = 0;

    /** @brief Pure virtual callback invoked when the scene loses active focus. */
    virtual void onExit() = 0;

    /**
     * @brief Dispatches an input action to `sDoAction` unless blocked by scene state constraints.
     * @param action Input action event payload to process.
     */
    virtual void doAction(const Action& action);

    /**
     * @brief Receives the sticks and triggers of the controller every frame. Buttons come as actions.
     * @param pad What the controller is doing now.
     */
    virtual void sPad(const PadState& pad) { (void)pad; }

    /**
     * @brief What a key or a button does in this scene at the moment. Empty for nothing.
     */
    virtual std::string_view actionFor(const Input& input) const;

    /** @brief Whether the player is writing something, so that keys are letters and not actions. */
    virtual bool isTyping() const { return false; }

    /** @brief The options open over the scene, which stands still until onResume(). */
    virtual void onPause() {}
    virtual void onResume() {}

    /**
     * @brief Retrieves pointer to active Head-Up Display (HUD) if implemented by derived scene.
     * @return Pointer to scene `HUD` instance, or `nullptr` if no HUD exists.
     */
    virtual HUD* getHUD() const { return nullptr; }

    /**
     * @brief Advances scene simulation by a fixed number of logical frames.
     * @param frames Count of frame updates to step through.
     */
    void simulate(const size_t frames);

    /**
     * @brief Binds a key or a button to a named action, for as long as the scene exists.
     */
    void registerAction(const Input& input, std::string_view actionName) { m_actions[input] = std::string(actionName); }

    /**
     * @brief Gets active viewport pixel width from game engine context.
     * @return Viewport width in pixels.
     */
    size_t width() const;

    /**
     * @brief Gets active viewport pixel height from game engine context.
     * @return Viewport height in pixels.
     */
    size_t height() const;

    /**
     * @brief Gets cumulative count of simulated frames elapsed in scene lifetime.
     * @return Current frame counter value.
     */
    size_t currentFrame() const;
           
    /**
     * @brief Checks whether the scene has requested termination.
     * @return `true` if scene has ended, `false` otherwise.
     */
    bool hasEnded() const;
};