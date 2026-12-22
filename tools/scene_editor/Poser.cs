using System.Numerics;
using OpenKh.Common;
using OpenKh.Game.Infrastructure;
using OpenKh.Kh2;
using OpenKh.Kh2Anim.Mset;
using OpenKh.Kh2Anim.Mset.Interfaces;

namespace SceneEditor;

// The PS2 game's own animation code (OpenKh.Kh2AnimEmu): solves the legs too.
public class Poser
{
    class Clip { public string Motion; public IAnimMatricesProvider Pose; public double At; }
    readonly Dictionary<int, Clip> clips = new();  // by actor
    readonly Dictionary<string, byte[]> files = new();
    readonly IDataContent content;
    public bool Quiet;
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

    public Matrix4x4[] Bones(int id, string model, string folder, Spot spot)
    {
        if (!clips.TryGetValue(id, out var clip) || clip.Motion != spot.Motion)
        {
            clips[id] = clip = new Clip { Motion = spot.Motion };
            var w = spot.Motion.Split("anm_")[^1].Split('/');  // as OpenKH's EventPlayer.GetAnmPath
            var file = w.Length < 2 ? "" : $"{w[0]}/{folder}/{w[1]}.anb";
            file = new[] { "anm/fm/", "anm/us/" }.Select(p => p + file).FirstOrDefault(content.FileExists);
            if (file == null) { if (!Quiet) Console.WriteLine($"no animation: {spot.Motion} for {folder}"); return null; }
            try { clip.Pose = new AnbIndir(Bar.Read(Open(file))).GetAnimProvider(Open($"obj/{model}.mdlx")); }
            catch (Exception e) { if (!Quiet) Console.WriteLine($"animation {file} on {model}: {e.Message}"); return null; }
        }
        if (clip.Pose == null) return null;
        double t = spot.MotionFrame, end = clip.Pose.FrameEnd, loop = clip.Pose.FrameLoop;
        if (t > end) t = spot.Loops && end > loop ? loop + (t - loop) % (end - loop) : end;
        var bones = clip.Pose.ProvideMatrices(t - clip.At);
        clip.At = t;
        return bones;
    }
}
