// Kochi Rush (Unity prototype) - URP post processing set up from code: ACES tonemapping,
// bloom, colour grading, vignette, SMAA and longer shadow distance.
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;

namespace KochiRush
{
    public static class KRPostFX
    {
        public static void Setup(Camera cam)
        {
            var camData = cam.GetUniversalAdditionalCameraData();
            camData.renderPostProcessing = true;
            camData.antialiasing = AntialiasingMode.SubpixelMorphologicalAntiAliasing;
            camData.antialiasingQuality = AntialiasingQuality.High;
            camData.renderShadows = true;
            cam.allowHDR = true;

            var go = new GameObject("PostFX");
            var vol = go.AddComponent<Volume>();
            vol.isGlobal = true;
            vol.priority = 10f;
            var p = ScriptableObject.CreateInstance<VolumeProfile>();
            p.Add<Tonemapping>(true).mode.Override(TonemappingMode.ACES);
            var bloom = p.Add<Bloom>(true);
            bloom.intensity.Override(0.7f);
            bloom.threshold.Override(1.05f);
            bloom.scatter.Override(0.65f);
            var ca = p.Add<ColorAdjustments>(true);
            ca.postExposure.Override(0.35f);
            ca.contrast.Override(14f);
            ca.saturation.Override(12f);
            p.Add<WhiteBalance>(true).temperature.Override(10f);
            var vg = p.Add<Vignette>(true);
            vg.intensity.Override(0.26f);
            vg.smoothness.Override(0.4f);
            vol.sharedProfile = p;

            // longer shadows and 4 cascades for a 1 km map (changes the active URP asset)
            if (GraphicsSettings.currentRenderPipeline is UniversalRenderPipelineAsset urp)
            {
                urp.shadowDistance = Mathf.Max(urp.shadowDistance, 260f);
                urp.shadowCascadeCount = 4;
                urp.supportsHDR = true;
                if (urp.msaaSampleCount < 2) urp.msaaSampleCount = 2;
            }
            else
            {
                Debug.LogWarning("Kochi Rush: the project is not using URP; post processing is off. Use the Universal 3D template.");
            }
        }
    }
}
