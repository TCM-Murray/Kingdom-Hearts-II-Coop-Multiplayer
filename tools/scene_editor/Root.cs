using System.Collections.Concurrent;
using System.Numerics;
using OpenKh.Common;
using OpenKh.Kh2;

namespace SceneEditor;

// The way a motion carries its actor, a walk's most of all: the root record of its file. The game takes it out of the pose it
// draws and puts it into the actor's place, step by step (F1536), so he is still there when his next motion begins.
public class Root
{
    readonly Motion.InterpolatedMotion motion;
    readonly float first;  // the motion's first frame, in the file's time: 60ths of a second
    readonly double end, back;  // as Ps2Motion's, in scene frames
    static readonly ConcurrentDictionary<string, Root> all = new(StringComparer.OrdinalIgnoreCase);

    // null: a motion that stays in place, or no such file.
    public static Root Of(string folder, string path) => all.GetOrAdd($"{folder}/{path}", _ =>
    {
        if (path.Split("anm_")[^1].Split('/') is not [var world, var name]) return null;
        var file = new[] { "us", "fm" }.Select(l => Path.Combine(Program.Folders.Data, "anm", l, world, folder, name + ".anb")).FirstOrDefault(File.Exists);
        if (file == null) return null;
        try
        {
            using var f = File.OpenRead(file);
            var bytes = Bar.Read(f).First(e => e.Type == Bar.EntryType.Motion).Stream.ReadAllBytes();
            const int Head = 0x90;
            if (BitConverter.ToInt32(bytes, Head) != 0 || BitConverter.ToInt32(bytes, Head + BitConverter.ToInt32(bytes, Head + 0x2C) + 0xC) == 0) return null;  // F1537
            return new Root(new(new MemoryStream(bytes)));
        }
        catch (Exception) { return null; }  // one OpenKH can't read isn't drawn either
    });

    Root(Motion.InterpolatedMotion m)
    {
        var f = m.InterpolatedMotionHeader.FrameData;
        (motion, first) = (m, f.FrameStart * 60 / f.FramesPerSecond);
        (end, back) = ((f.FrameEnd - f.FrameStart) * 30 / f.FramesPerSecond, (f.FrameReturn - f.FrameStart) * 30 / f.FramesPerSecond);
    }

    // Where the walk is at a frame, in the pose's axes; turn in radians.
    (Vector3 Way, float Turn) Now(double frame)
    {
        var (r, q) = (motion.RootPosition, first + (float)frame * 2);
        return (new(Curve(6, r.TranslateX, q), Curve(7, r.TranslateY, q), Curve(8, r.TranslateZ, q)), Curve(4, r.RotateY, q));
    }
    public Matrix4x4 At(double frame) => Now(Poser.Wrap(frame, end, back)) is var n ? Matrix4x4.CreateRotationY(n.Turn) * Matrix4x4.CreateTranslation(n.Way) : default;
    // The same with every round of the motion's own loop counted: he walks on.
    public (Vector3 Way, float Turn) Gone(double frame)
    {
        var now = Now(Poser.Wrap(frame, end, back));
        if (frame < end || back >= end) return now;
        int rounds = (int)((frame - end) / (end - back)) + 1;
        var (a, b) = (Now(back), Now(end));
        return (now.Way + rounds * (b.Way - a.Way), now.Turn + rounds * (b.Turn - a.Turn));
    }

    // One of its nine curves (exe+0x1D30C0). Before the first key and after the last one: that value, on along its slope,
    // round again, or 0. The file's numbers have no sign: bb_event_103 has keys past 32,767.
    float Curve(int which, float still, float tick)
    {
        int id = motion.RootPosition.FCurveId[which];
        if (id < 0) return still;
        var c = id < motion.FCurvesForward.Count ? motion.FCurvesForward[id] : motion.FCurvesInverse[id - motion.FCurvesForward.Count];
        (float Time, float Value, Motion.Key Key) Of(int i) => motion.FCurveKeys[(ushort)c.KeyStartId + i] is var k ? (motion.KeyTimes[k.Type_Time >> 2 & 0x3FFF], motion.KeyValues[(ushort)k.ValueId], k) : default;
        var (a, last) = (Of(0), Of(c.KeyCount - 1));
        int rule = tick < a.Time ? c.Channel >> 4 & 3 : tick > last.Time ? c.Channel >> 6 & 3 : 0;
        if (rule == 3) return 0;
        if (rule == 1) return tick < a.Time ? a.Value + (tick - a.Time) * motion.KeyTangents[(ushort)a.Key.LeftTangentId] : last.Value + (tick - last.Time) * motion.KeyTangents[(ushort)last.Key.RightTangentId];
        if (rule == 2 && last.Time > a.Time) tick -= MathF.Floor((tick - a.Time) / (last.Time - a.Time)) * (last.Time - a.Time);
        if (tick <= a.Time) return a.Value;
        for (int i = 1; i < c.KeyCount; ++i)
        {
            var b = Of(i);
            if (tick >= b.Time) { a = b; continue; }
            float span = b.Time - a.Time, n = (tick - a.Time) / span, n2 = n * n, n3 = n2 * n;
            if (which is 3 or 4 or 5 && span <= 2 && Math.Abs(b.Value - a.Value) >= 3) return a.Value;  // the same angle, a round on
            return (a.Key.Type_Time & 3) switch
            {
                0 => a.Value,
                1 => a.Value + (b.Value - a.Value) * n,
                _ => a.Value * (2 * n3 - 3 * n2 + 1) + b.Value * (3 * n2 - 2 * n3)
                    + span * (motion.KeyTangents[(ushort)a.Key.RightTangentId] * (n3 - 2 * n2 + n) + motion.KeyTangents[(ushort)b.Key.LeftTangentId] * (n3 - n2)),
            };
        }
        return a.Value;
    }
}
