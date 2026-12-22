using System.Collections.Concurrent;
using System.Numerics;
using OpenKh.Common;
using OpenKh.Game.Infrastructure;
using OpenKh.Kh2;
using OpenKh.Kh2Anim.Mset;
using OpenKh.Kh2Anim.Mset.Interfaces;

namespace SceneEditor;

// The PS2 game's own animation code (OpenKh.Kh2AnimEmu): solves the legs too. Bones may be called from several threads.
public class Poser
{
    // One motion of one actor: an emulated PS2 of its own (32 MB), so few are kept. A pose takes up to 15 ms.
    class Clip
    {
        public IAnimMatricesProvider Pose;
        public double At;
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
    public int Motions = 1;  // kept per actor; the stage has the next ones ready while it plays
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
        file = new[] { "anm/fm/", "anm/us/" }.Select(p => p + file).FirstOrDefault(content.FileExists);
        if (file == null) { if (!Quiet) Console.WriteLine($"no animation: {motion} for {folder}"); return clip; }
        try { clip.Pose = new AnbIndir(Bar.Read(Open(file))).GetAnimProvider(Open($"obj/{model}.mdlx")); }
        catch (Exception e) { if (!Quiet) Console.WriteLine($"animation {file} on {model}: {e.Message}"); }
        return clip;
    }

    public Matrix4x4[] Bones(int id, string model, string folder, Spot spot)
    {
        bool made = false;
        var clip = clips.GetOrAdd((id, spot.Motion), _ => { made = true; return new(() => Make(model, folder, spot.Motion)); }).Value;
        clip.Used = Interlocked.Increment(ref uses);
        if (made)
            foreach (var old in clips.Where(c => c.Key.Actor == id && c.Value.IsValueCreated).OrderByDescending(c => c.Value.Value.Used).Skip(Motions))
                clips.TryRemove(old.Key, out _);
        if (clip.Pose == null) return null;
        double t = spot.MotionFrame, end = clip.Pose.FrameEnd, loop = clip.Pose.FrameLoop;
        if (t > end) t = spot.Loops && end > loop ? loop + (t - loop) % (end - loop) : end;
        if (clip.Done.TryGetValue(t, out var bones)) return bones;
        lock (clip)
        {
            if (clip.Done.TryGetValue(t, out bones)) return bones;
            bones = clip.Pose.ProvideMatrices(t - clip.At);
            clip.At = t;
            clip.Done[t] = bones;
            clip.Order.Enqueue(t);
            if (clip.Order.Count > Poses) clip.Done.TryRemove(clip.Order.Dequeue(), out _);
        }
        return bones;
    }
}
