// Kochi Rush (Unity prototype) - keyboard and gamepad input. Works with the Input System
// package (the Unity 6 default) or the legacy Input Manager, whichever the project has on.
using UnityEngine;
#if ENABLE_INPUT_SYSTEM
using UnityEngine.InputSystem;
#endif

namespace KochiRush
{
    public static class KRInput
    {
        public static float Throttle, Brake, Steer;
        public static bool Handbrake, Boost;
        public static bool CameraPressed, ResetPressed, StartPressed, PausePressed, HelpPressed;

        /// <summary>Call once per frame from Update.</summary>
        public static void Poll()
        {
            Throttle = Brake = Steer = 0f;
            Handbrake = Boost = false;
            CameraPressed = ResetPressed = StartPressed = PausePressed = HelpPressed = false;
#if ENABLE_INPUT_SYSTEM
            var kb = Keyboard.current;
            if (kb != null)
            {
                if (kb[Key.W].isPressed || kb[Key.UpArrow].isPressed) Throttle = 1f;
                if (kb[Key.S].isPressed || kb[Key.DownArrow].isPressed) Brake = 1f;
                if (kb[Key.A].isPressed || kb[Key.LeftArrow].isPressed) Steer -= 1f;
                if (kb[Key.D].isPressed || kb[Key.RightArrow].isPressed) Steer += 1f;
                Handbrake = kb[Key.Space].isPressed;
                Boost = kb[Key.LeftShift].isPressed || kb[Key.RightShift].isPressed;
                CameraPressed = kb[Key.C].wasPressedThisFrame;
                ResetPressed = kb[Key.R].wasPressedThisFrame;
                StartPressed = kb[Key.Enter].wasPressedThisFrame || kb[Key.E].wasPressedThisFrame;
                PausePressed = kb[Key.P].wasPressedThisFrame || kb[Key.Escape].wasPressedThisFrame;
                HelpPressed = kb[Key.H].wasPressedThisFrame;
            }
            var gp = Gamepad.current;
            if (gp != null)
            {
                Throttle = Mathf.Max(Throttle, gp.rightTrigger.ReadValue());
                Brake = Mathf.Max(Brake, gp.leftTrigger.ReadValue());
                float sx = gp.leftStick.ReadValue().x;
                if (Mathf.Abs(sx) > 0.2f) Steer = sx;
                Handbrake |= gp.buttonSouth.isPressed;
                Boost |= gp.buttonWest.isPressed || gp.rightShoulder.isPressed;
                CameraPressed |= gp.buttonNorth.wasPressedThisFrame;
                ResetPressed |= gp.selectButton.wasPressedThisFrame;
                StartPressed |= gp.buttonEast.wasPressedThisFrame;
                PausePressed |= gp.startButton.wasPressedThisFrame;
            }
#elif ENABLE_LEGACY_INPUT_MANAGER
            if (Input.GetKey(KeyCode.W) || Input.GetKey(KeyCode.UpArrow)) Throttle = 1f;
            if (Input.GetKey(KeyCode.S) || Input.GetKey(KeyCode.DownArrow)) Brake = 1f;
            if (Input.GetKey(KeyCode.A) || Input.GetKey(KeyCode.LeftArrow)) Steer -= 1f;
            if (Input.GetKey(KeyCode.D) || Input.GetKey(KeyCode.RightArrow)) Steer += 1f;
            Handbrake = Input.GetKey(KeyCode.Space);
            Boost = Input.GetKey(KeyCode.LeftShift) || Input.GetKey(KeyCode.RightShift);
            CameraPressed = Input.GetKeyDown(KeyCode.C);
            ResetPressed = Input.GetKeyDown(KeyCode.R);
            StartPressed = Input.GetKeyDown(KeyCode.Return) || Input.GetKeyDown(KeyCode.E);
            PausePressed = Input.GetKeyDown(KeyCode.P) || Input.GetKeyDown(KeyCode.Escape);
            HelpPressed = Input.GetKeyDown(KeyCode.H);
#endif
            Steer = Mathf.Clamp(Steer, -1f, 1f);
        }
    }
}
