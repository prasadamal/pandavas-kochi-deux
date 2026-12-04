// Kochi Rush (Unity prototype) - chase camera with speed-based distance and field of view,
// drift lag and shake. C cycles: far chase, near chase, bumper.
using UnityEngine;

namespace KochiRush
{
    [RequireComponent(typeof(Camera))]
    public class KRChaseCam : MonoBehaviour
    {
        public KRCar Target;
        public int Mode;
        public float Shake;
        public Camera Cam;

        float _yaw, _fov = 68f;
        Vector3 _pos;
        int _snapFrames = 2;

        void Awake()
        {
            Cam = GetComponent<Camera>();
            Cam.nearClipPlane = 0.15f;
            Cam.farClipPlane = 3500f;
        }

        public void Cycle() => Mode = (Mode + 1) % 3;

        /// <summary>Jump straight to the target (after a teleport). Holds for a couple of frames
        /// because the car itself moves on its next physics step.</summary>
        public void Snap() => _snapFrames = 3;

        public bool IsBehind(Vector3 p) => Cam.WorldToViewportPoint(p).z < 0f;

        void LateUpdate()
        {
            // Rigidbodies are interpolated, so following the transform in LateUpdate is smooth.
            if (Target == null) return;
            float dt = Time.deltaTime;
            if (dt <= 0f) return;
            var t = Target.transform;
            var fwd = t.forward;
            fwd.y = 0f;
            if (fwd.sqrMagnitude < 0.0001f) fwd = Vector3.forward;
            fwd.Normalize();
            float carYaw = Mathf.Atan2(fwd.x, fwd.z);
            bool snap = _snapFrames > 0;
            if (snap) { _yaw = carYaw; _snapFrames--; }
            float k = 1f - Mathf.Exp(-(Target.Drifting ? 3.5f : 6f) * dt);
            _yaw += Mathf.DeltaAngle(_yaw * Mathf.Rad2Deg, carYaw * Mathf.Rad2Deg) * Mathf.Deg2Rad * k;
            var camFwd = new Vector3(Mathf.Sin(_yaw), 0f, Mathf.Cos(_yaw));
            float spd = Mathf.Abs(Target.FwdSpeed);
            float dist = 7f + spd * 0.035f;
            float height = 2.4f + spd * 0.006f;
            if (Mode == 1) { dist *= 0.7f; height *= 0.8f; }
            var desired = t.position - camFwd * dist + Vector3.up * height;
            var look = t.position + camFwd * 5f + Vector3.up * 1.1f;
            if (Mode == 2)
            {
                desired = t.position + t.up * 1.05f + t.forward * 0.6f;
                look = desired + t.forward * 10f;
                _pos = desired;
            }
            else if (snap)
            {
                _pos = desired;
            }
            else
            {
                _pos = Vector3.Lerp(_pos, desired, 1f - Mathf.Exp(-10f * dt));
                _pos.y = Mathf.Max(_pos.y, t.position.y + 0.8f);   // never dip into the road
            }
            var shakeOff = Vector3.zero;
            if (Shake > 0f)
            {
                Shake = Mathf.Max(0f, Shake - dt * 1.8f);
                shakeOff = Random.insideUnitSphere * Shake * 0.35f;
            }
            if (Target.Boosting) shakeOff += new Vector3(Random.Range(-1f, 1f), Random.Range(-1f, 1f), 0f) * 0.03f;
            transform.position = _pos + shakeOff;
            transform.LookAt(look + shakeOff * 0.5f, Vector3.up);
            float wantFov = 64f + spd * 0.22f + (Target.Boosting ? 10f : 0f);
            _fov = Mathf.Lerp(_fov, Mathf.Clamp(wantFov, 60f, 98f), 1f - Mathf.Exp(-4f * dt));
            Cam.fieldOfView = _fov;
        }
    }
}
