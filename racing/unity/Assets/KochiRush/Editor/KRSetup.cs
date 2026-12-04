// Kochi Rush (Unity prototype) - one-time editor setup. When the project is opened it creates
// the scene (an empty scene with a KRGame object), adds it to the build, saves the materials
// that keep the URP shaders in builds, and switches the URP renderer to Forward+.
// Run it again any time from the menu: Kochi Rush > Set Up Project.
using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;

namespace KochiRush.EditorTools
{
    [InitializeOnLoad]
    public static class KRSetup
    {
        const string Root = "Assets/KochiRush";
        const string ScenePath = Root + "/KochiRush.unity";
        const string ResDir = Root + "/Resources";

        static KRSetup()
        {
            EditorApplication.delayCall += () =>
            {
                if (!File.Exists(ScenePath) && !EditorApplication.isPlayingOrWillChangePlaymode) Run();
            };
        }

        [MenuItem("Kochi Rush/Set Up Project")]
        public static void Run()
        {
            if (GraphicsSettings.currentRenderPipeline == null)
                Debug.LogError("Kochi Rush: this project does not use URP. Create a project from the Universal 3D template and copy Assets/KochiRush into it.");
            Directory.CreateDirectory(ResDir);
            MakeMaterial("KR_Lit", "Universal Render Pipeline/Lit", null);
            MakeMaterial("KR_LitEmissive", "Universal Render Pipeline/Lit", m =>
            {
                m.EnableKeyword("_EMISSION");
                m.SetColor("_EmissionColor", Color.white);
            });
            MakeMaterial("KR_Sky", "Skybox/Procedural", null);
            MakeMaterial("KR_Smoke", "Universal Render Pipeline/Particles/Unlit", m =>
            {
                m.SetFloat("_Surface", 1f);
                m.SetFloat("_Blend", 0f);
                m.SetFloat("_ZWrite", 0f);
                m.SetFloat("_SrcBlend", (float)BlendMode.SrcAlpha);
                m.SetFloat("_DstBlend", (float)BlendMode.OneMinusSrcAlpha);
                m.EnableKeyword("_SURFACE_TYPE_TRANSPARENT");
                m.renderQueue = (int)RenderQueue.Transparent;
            });
            UseForwardPlus();
            AssetDatabase.SaveAssets();

            if (!File.Exists(ScenePath))
            {
                if (!EditorSceneManager.SaveCurrentModifiedScenesIfUserWantsTo()) return;
                var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                new GameObject("KochiRush").AddComponent<KRGame>();
                EditorSceneManager.SaveScene(scene, ScenePath);
            }
            var scenes = EditorBuildSettings.scenes;
            bool listed = false;
            foreach (var s in scenes) if (s.path == ScenePath) listed = true;
            if (!listed)
            {
                var list = new EditorBuildSettingsScene[scenes.Length + 1];
                list[0] = new EditorBuildSettingsScene(ScenePath, true);
                for (int k = 0; k < scenes.Length; k++) list[k + 1] = scenes[k];
                EditorBuildSettings.scenes = list;
            }
            if (EditorSceneManager.GetActiveScene().path != ScenePath && EditorSceneManager.SaveCurrentModifiedScenesIfUserWantsTo())
                EditorSceneManager.OpenScene(ScenePath);
            Debug.Log("Kochi Rush: set up done. Press Play.");
        }

        static void MakeMaterial(string name, string shader, System.Action<Material> configure)
        {
            string path = ResDir + "/" + name + ".mat";
            if (AssetDatabase.LoadAssetAtPath<Material>(path) != null) return;
            var sh = Shader.Find(shader);
            if (sh == null)
            {
                Debug.LogWarning("Kochi Rush: shader not found: " + shader + " (is this a URP project?)");
                return;
            }
            var m = new Material(sh);
            configure?.Invoke(m);
            AssetDatabase.CreateAsset(m, path);
        }

        static void UseForwardPlus()
        {
            foreach (var guid in AssetDatabase.FindAssets("t:UniversalRendererData"))
            {
                var rd = AssetDatabase.LoadAssetAtPath<UniversalRendererData>(AssetDatabase.GUIDToAssetPath(guid));
                if (rd == null || rd.renderingMode == RenderingMode.ForwardPlus) continue;
                rd.renderingMode = RenderingMode.ForwardPlus;
                EditorUtility.SetDirty(rd);
            }
        }
    }
}
