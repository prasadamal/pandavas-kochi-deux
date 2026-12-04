// Kochi Rush (Unity prototype) - data classes for world.json (shared with the Godot and Unreal builds).
// The file is in Godot's frame (x east, y up, z south). KRWorld converts to Unity (z north).
using System;

namespace KochiRush
{
    [Serializable] public class KRPart { public string mat; public float[] v; public int[] i; }
    [Serializable] public class KRChunk { public string name; public KRPart[] parts; }
    [Serializable] public class KRMaterial { public string id; public float[] color; public float rough; public float metal; public float[] emit; public float emitStrength; public bool twoSided; }
    [Serializable] public class KRSun { public float heading; public float elevation; public float[] color; public float energy; }
    [Serializable] public class KRSky { public float[] top; public float[] horizon; public float[] ground; public float[] fog; }
    [Serializable] public class KRPaints { public float[] player; public float[] rival; public float[] police; public float[] traffic; }
    [Serializable] public class KRWater { public float y; public float size; }
    [Serializable] public class KRCollider { public float[] p; public float[] s; public float yaw; public float pitch; public string surf; }
    [Serializable] public class KRLight { public float[] p; public float[] c; public float range; public float energy; }
    [Serializable] public class KRProp { public string type; public float[] p; public float yaw; }
    [Serializable] public class KRPropType { public string type; public KRPart[] parts; public float[] s; public float mass; }
    [Serializable] public class KRPath { public string name; public string kind; public bool closed; public float speed; public float[] pts; }
    [Serializable] public class KRGraph { public float[] nodes; public int[] edges; }
    [Serializable] public class KRPose { public float[] p; public float yaw; }
    [Serializable] public class KRCheckpoint { public float[] p; public float yaw; public float w; }
    [Serializable] public class KREvent { public string name; public string kind; public int laps; public KRPose start; public KRCheckpoint[] checkpoints; public float[] line; public bool closed; public KRPose[] grid; }
    [Serializable] public class KRTrap { public string name; public float[] p; public float yaw; public float w; }
    [Serializable] public class KRMinimapLine { public float w; public bool closed; public float[] pts; }
    [Serializable] public class KRWheel { public float[] p; public float r; public float w; public bool steer; public bool drive; }
    [Serializable] public class KRBox { public float[] p; public float[] s; }
    [Serializable] public class KRCarSpec { public string id; public KRPart[] parts; public KRWheel[] wheels; public KRBox collider; public float mass; public float[] head; }

    [Serializable]
    public class KRTuning
    {
        public float mass, maxSpeed, boostMaxSpeed, accel, boostAccel, brake, reverseSpeed, grip, driftGrip;
        public float yawRateLow, latAccel, driftYawRate, yawResponse, suspensionRest, springK, damperC;
        public float downforce, airGravity, dragQuad, coastDecel, boostDrain, driftFill, nearMissFill, airFill, takedownFill;
    }

    [Serializable]
    public class KRData
    {
        public int version;
        public string name;
        public KRSun sun;
        public KRSky sky;
        public KRMaterial[] materials;
        public KRPaints paints;
        public KRWater water;
        public KRChunk[] chunks;
        public KRCollider[] colliders;
        public KRLight[] lights;
        public KRProp[] props;
        public KRPropType[] propTypes;
        public KRPath[] paths;
        public KRGraph graph;
        public KREvent[] events;
        public KRTrap[] traps;
        public KRMinimapLine[] minimap;
        public KRPose spawn;
        public KRCarSpec[] cars;
        public KRPart[] wheel;
        public KRTuning tuning;
    }
}
