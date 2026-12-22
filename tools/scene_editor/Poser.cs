using System.Collections.Concurrent;
using System.Numerics;
using OpenKh.Common;
using OpenKh.Game.Infrastructure;

namespace SceneEditor;

// The PS2 game's own animation code (OpenKh.Kh2AnimEmu): solves the legs too. Bones may be called from several threads.
public class Poser
{
    // One motion of one actor: an emulated PS2 of its own (32 MB), so few are kept. A pose takes up to 15 ms.
    class Clip
    {
        public Ps2Motion Pose;
        public long Used;
        public readonly ConcurrentDictionary<double, Matrix4x4[]> Done = new();  // the last poses, by motion frame
        public readonly Queue<double> Order = new();
    }
    const int Poses = 48;  // kept per motion; more than Stage.Next
    readonly ConcurrentDictionary<(int Actor, string Motion), Lazy<Clip>> clips = new();
    readonly ConcurrentDictionary<string, byte[]> files = new();
    readonly IDataContent content;
    long uses;
    public bool Quiet;
    public int Motions = 2;  // kept per actor, for a blend; the stage has the next ones ready while it plays
    public Poser(IDataContent content) => this.content = content;
    public void Clear() => clips.Clear();

    public MemoryStream Open(string file)
    {
        if (!files.TryGetValue(file, out var bytes))
        {
            using var s = content.FileOpen(file);
            files[file] = bytes = s.ReadAllBytes();
        }
        return new MemoryStream(bytes);
    }

    Clip Make(string model, string folder, string motion)
    {
        var clip = new Clip();
        var w = motion.Split("anm_")[^1].Split('/');  // as OpenKH's EventPlayer.GetAnmPath
        var file = w.Length < 2 ? "" : $"{w[0]}/{folder}/{w[1]}.anb";
        // English first, as the game: the other set has the same names with the Japanese lip sync.
        file = new[] { "anm/us/", "anm/fm/" }.Select(p => p + file).FirstOrDefault(content.FileExists);
        if (file == null) { if (!Quiet) Console.WriteLine($"no animation: {motion} for {folder}"); return clip; }
        try { clip.Pose = new(Open(file), Open($"obj/{model}.mdlx")); }
        catch (Exception e) { if (!Quiet) Console.WriteLine($"animation {file} on {model}: {e.Message}"); }
        return clip;
    }

    // null: no such file, or one the emulator can't play.
    public Matrix4x4[] Bones(int id, string model, string folder, Spot spot)
    {
        var bones = Solve(id, model, folder, spot.Motion, spot.MotionFrame);
        if (bones != null) bones = Free(bones, spot.Free);
        if (spot.Blend >= 1 || bones == null || Solve(id, model, folder, spot.Before, spot.BeforeFrame) is not { } from) return bones;
        return Free(from, spot.BeforeFree).Zip(bones, (a, b) => Mix(a, b, spot.Blend)).ToArray();
    }

    // A pose without the walk in it: that is in the actor's place (Root).
    public static Matrix4x4[] Free(Matrix4x4[] bones, Matrix4x4? walk) => walk is { } w && Matrix4x4.Invert(w, out var back) ? bones.Select(b => b * back).ToArray() : bones;

    static Matrix4x4 Mix(Matrix4x4 a, Matrix4x4 b, float n) =>
        Matrix4x4.Decompose(a, out var s, out var r, out var t) && Matrix4x4.Decompose(b, out var s2, out var r2, out var t2)
            ? Matrix4x4.CreateScale(Vector3.Lerp(s, s2, n)) * Matrix4x4.CreateFromQuaternion(Quaternion.Slerp(r, r2, n)) * Matrix4x4.CreateTranslation(Vector3.Lerp(t, t2, n))
            : Matrix4x4.Lerp(a, b, n);

    // Past its end a motion goes on from its return frame, as the game's clock does (exe+0x3C6740); one that returns to its
    // end is played once and stays there.
    public static double Wrap(double t, double end, double back) => t < end ? t : back < end ? back + (t - end) % (end - back) : end;

    Matrix4x4[] Solve(int id, string model, string folder, string motion, double t)
    {
        bool made = false;
        var clip = clips.GetOrAdd((id, motion), _ => { made = true; return new(() => Make(model, folder, motion)); }).Value;
        clip.Used = Interlocked.Increment(ref uses);
        if (made)
            foreach (var old in clips.Where(c => c.Key.Actor == id && c.Value.IsValueCreated).OrderByDescending(c => c.Value.Value.Used).Skip(Motions))
                clips.TryRemove(old.Key, out _);
        if (clip.Pose == null) return null;
        t = Wrap(t, clip.Pose.End, clip.Pose.Return);
        if (clip.Done.TryGetValue(t, out var bones)) return bones;
        lock (clip)
        {
            if (clip.Done.TryGetValue(t, out bones)) return bones;
            bones = clip.Pose.At(t);
            clip.Done[t] = bones;
            clip.Order.Enqueue(t);
            if (clip.Order.Count > Poses) clip.Done.TryRemove(clip.Order.Dequeue(), out _);
        }
        return bones;
    }
}
