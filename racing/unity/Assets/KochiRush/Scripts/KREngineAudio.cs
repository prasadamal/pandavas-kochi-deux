// Kochi Rush (Unity prototype) - all sound is synthesised in OnAudioFilterRead: engine note
// from a fake gearbox, tyre squeal, boost roar and a two-tone siren. No audio files needed.
using UnityEngine;

namespace KochiRush
{
    [RequireComponent(typeof(AudioSource))]
    public class KREngineAudio : MonoBehaviour
    {
        public KRCar Car;
        public float SirenLevel;      // 0..1, set by the game from the nearest police car
        public int Gear = 1;

        static readonly float[] Gears = { 0f, 14f, 27f, 40f, 53f, 66f, 999f };

        // written on the main thread, read on the audio thread
        volatile float _inc, _load, _squeal, _roar, _sirenF, _siren;
        float _rate = 48000f, _rpm = 900f, _sirenT;
        // audio-thread state
        double _ph, _ph2, _sirenPh;
        float _noiseLp, _squealLp;
        uint _rng = 22222u;

        void Start()
        {
            _rate = AudioSettings.outputSampleRate;
            var src = GetComponent<AudioSource>();
            // a silent looping clip keeps the source running; the filter below writes the sound
            src.clip = AudioClip.Create("kr_silence", 1024, 1, (int)_rate, false);
            src.loop = true;
            src.spatialBlend = 0f;
            src.volume = 0.55f;
            src.Play();
        }

        void Update()
        {
            if (Car == null) return;
            float dt = Time.deltaTime;
            float spd = Mathf.Abs(Car.FwdSpeed);
            Gear = 1;
            while (Gear < Gears.Length - 2 && spd > Gears[Gear]) Gear++;
            float lo = Gears[Gear - 1];
            float hi = Gear < Gears.Length - 1 ? Gears[Gear] : 80f;
            float t = Mathf.Clamp01((spd - lo) / Mathf.Max(hi - lo, 1f));
            float targetRpm = Car.Throttle > 0.05f || spd > 2f ? 1500f + t * 5200f : 900f;
            if (!Car.Grounded && Car.Throttle > 0.1f) targetRpm = 7200f;
            _rpm = Mathf.Lerp(_rpm, targetRpm, 1f - Mathf.Exp(-10f * dt));
            _load = 0.55f + 0.45f * Car.Throttle;
            _squeal = Car.Grounded && (Car.Drifting || (Car.Handbrake && spd > 8f)) ? Mathf.Clamp(spd / 30f, 0.2f, 1f) * 0.32f : 0f;
            _roar = Car.Boosting ? 0.25f : 0f;
            _sirenT += dt;
            _sirenF = (_sirenT % 1f) < 0.5f ? 720f : 960f;
            _siren = Time.timeScale > 0f ? SirenLevel : 0f;
            if (Time.timeScale == 0f) _load = 0f;
            _inc = 2f * Mathf.PI * (_rpm / 60f * 2f) / _rate;
        }

        float Noise()
        {
            _rng ^= _rng << 13; _rng ^= _rng >> 17; _rng ^= _rng << 5;
            return (_rng & 0xFFFFFF) / (float)0xFFFFFF * 2f - 1f;
        }

        void OnAudioFilterRead(float[] data, int channels)
        {
            const double Tau = System.Math.PI * 2.0;
            float inc = _inc, load = _load, squeal = _squeal, roar = _roar, siren = _siren;
            double sirenInc = Tau * _sirenF / _rate;
            for (int i = 0; i < data.Length; i += channels)
            {
                _ph = (_ph + inc) % Tau;
                _ph2 = (_ph2 + inc * 0.5) % Tau;
                float ph = (float)_ph;
                float s = Mathf.Sin(ph) * 0.45f + Mathf.Sin(ph * 2f) * 0.22f + Mathf.Sin(ph * 3f) * 0.12f + Mathf.Sin((float)_ph2) * 0.25f;
                s = Mathf.Clamp(s * 1.6f, -1f, 1f) * 0.32f * load;
                float nz = Noise();
                _noiseLp += (nz - _noiseLp) * 0.08f;
                s += _noiseLp * (0.10f + roar) * (load > 0f ? 1f : 0f);
                if (squeal > 0f)
                {
                    _squealLp += (nz - _squealLp) * 0.6f;
                    s += Mathf.Sin(ph * 9.3f) * _squealLp * squeal;
                }
                if (siren > 0.01f)
                {
                    _sirenPh = (_sirenPh + sirenInc) % Tau;
                    s += (System.Math.Sin(_sirenPh) > 0.0 ? 1f : -1f) * 0.08f * siren;
                }
                for (int c = 0; c < channels; c++) data[i + c] = s;
            }
        }
    }
}
