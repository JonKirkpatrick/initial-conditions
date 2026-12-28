/**
 * @file GamepadMac.mm
 * @brief Reads the controller on macOS through Apple's GameController framework, which gives the triggers as well.
 */

#include "core/Gamepad.h"

#import <Foundation/Foundation.h>
#import <GameController/GameController.h>

bool Gamepad::readRaw(Raw& raw)
{
    @autoreleasepool
    {
        // Otherwise a button let go while another window is in front would stay down.
        // GameEngine leaves the controller alone meanwhile
        if (!GCController.shouldMonitorBackgroundEvents) GCController.shouldMonitorBackgroundEvents = YES;

        GCExtendedGamepad* pad = nil;
        for (GCController* controller in GCController.controllers)
            if ((pad = controller.extendedGamepad) != nil) break;
        if (pad == nil)
        {
            // Apple finds one a moment later than SFML, which has its sticks in a corner until it moves
            constexpr int PATIENCE = 120; // Frames
            Raw simple;
            if (!readSfml(simple)) m_unknown = 0;
            else if (m_unknown < PATIENCE) ++m_unknown;
            if (m_unknown < PATIENCE) return false;
            raw = simple;
            return true;
        }
        m_unknown = 0;

        // Holding View down is for macOS, which would keep back every press of it until it is sure
        if (pad.buttonOptions.preferredSystemGestureState != GCSystemGestureStateDisabled)
            pad.buttonOptions.preferredSystemGestureState = GCSystemGestureStateDisabled;

        // Apple counts upwards
        const auto way  = [](GCControllerDirectionPad* stick) { return sf::Vector2f(stick.xAxis.value, -stick.yAxis.value); };
        const auto held = [](GCControllerButtonInput* button) { return button != nil && button.pressed; };
        raw.left  = way(pad.leftThumbstick);
        raw.right = way(pad.rightThumbstick);
        raw.cross = way(pad.dpad);
        raw.brake = pad.leftTrigger.value;
        raw.gas   = pad.rightTrigger.value;
        raw.buttons = { held(pad.buttonA), held(pad.buttonB), held(pad.buttonX), held(pad.buttonY),
                        held(pad.buttonOptions), held(pad.buttonMenu), held(pad.leftShoulder), held(pad.rightShoulder) };
        raw.leftClick  = held(pad.leftThumbstickButton);
        raw.rightClick = held(pad.rightThumbstickButton);
        return true;
    }
}
