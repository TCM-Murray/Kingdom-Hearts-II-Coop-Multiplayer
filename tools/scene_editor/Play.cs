using System.Collections.Concurrent;
using System.Globalization;
using System.Numerics;
using OpenKh.Kh2;
using OpenKh.Kh2Anim.Mset;

namespace SceneEditor;

// Another of Sora's scene animations for Roxas, for some frames: a line "scene roxas play ...". What comes out of here must
// be what the DLL does (cutscene_twin.cpp, Own). Stands: where his body is as it begins, and how far the animation is turned
// for that. Begins: where the animation itself begins. Both from his place, so he goes on from where he stood.
public record Play(bool CloseUp, int From, int To, string Path, Placing Stands, Placing Begins)
{
    const int Soft = 10;  // kOwnBlend: the frames it blends in and out, where no camera cut hides it
    public string Name => Path.Split('/')[^1];
    public bool Meets(Play p) => p.CloseUp == CloseUp && p.From < To && From < p.To;

    public string Line => string.Create(CultureInfo.InvariantCulture, $"{(CloseUp ? "closeup" : "body")} {From} {To} {Path} {Stands.Side} {Stands.Forward} {Stands.Turn} {Begins.Side} {Begins.Forward}");
    public static Play Read(string[] w)
    {
        if (w.Length is not (4 or 9) || w[0].ToLowerInvariant() is not ("body" or "closeup") || !int.TryParse(w[1], out int from) || !int.TryParse(w[2], out int to)
            || from < 0 || to <= from || to > short.MaxValue || w[3].Length > 31 || w[3].Split('/') is not [{ Length: > 4 } folder, { Length: > 0 }] || !folder.StartsWith("anm_")) return null;
        var v = new float[5];
        for (int i = 4; i < w.Length; ++i)
            if (!float.TryParse(w[i], NumberStyles.Float, CultureInfo.InvariantCulture, out v[i - 4]) || !(Math.Abs(v[i - 4]) <= 5000)) return null;
        return new(w[0].Equals("closeup", StringComparison.OrdinalIgnoreCase), from, to, w[3], new(v[0], v[1], 0, v[2]), new(v[3], v[4], 0, 0));
    }

    // What his place gets for his body to stay where it was, `share` of the way out of the motion before, which had `was`.
    public Placing At(float share, Placing was)
    {
        float turn = was.Turn + share * (Stands.Turn - was.Turn);
        var body = new Placing(0, 0, 0, turn).Then(was.Back.Then(Stands).Part(share, Begins));  // where the game's mix of the two has it
        return new(Stands.Side - body.Side, Stands.Forward - body.Forward, 0, turn);
    }

    static Play Of(SceneLines m, Scene s, int id, Func<Play, int, bool> fits)
    {
        bool face = Scene.IsCloseUp(s.NameOf(id));
        return m.Plays.Find(p => p.CloseUp == face && fits(p, Math.Min(p.To, s.Leaves(id, p.From))) && s.Here(id, p.From));
    }

    // Where Roxas is, for a Sora actor of the scene: Sora's own place and animation, or one of these.
    public static Spot Twin(SceneLines m, Scene s, int id, int frame)
    {
        var spot = s.At(id, frame);
        if (!spot.Shown || m.Plays.Count == 0) return spot;
        void Out(int end)  // out of what he did until then
        {
            var was = Twin(m, s, id, end - 1);
            if (was.Shown) (spot.Before, spot.BeforeFrame, spot.BeforeFree) = (was.Motion, was.MotionFrame, was.Free); else spot.Blend = 1;
        }
        if (Of(m, s, id, (p, end) => frame >= p.From && frame < end) is { } on)
        {
            int soft = s.IsCut(on.From) ? 0 : Soft;
            (spot.Motion, spot.Free) = (on.Path, null);  // the DLL has its walk stay in the pose
            (spot.MotionFrame, spot.Blend) = Scene.Clock(new() { FrameStart = (short)on.From, LoopStart = -1, LoopEnd = -1, BlendFrame = (short)soft }, frame, true);
            if (spot.Blend < 1) Out(on.From);
            var was = soft == 0 ? null : Of(m, s, id, (p, end) => end == on.From);
            var walked = soft == 0 || s.StartsAt(id, on.From) != null ? null : s.At(id, on.From - 1).Root;
            spot.Own = on.At(spot.Blend, was?.At(1, Placing.None) ?? (walked is { } w ? Body(w) : Placing.None));
        }
        else if (Of(m, s, id, (p, end) => end <= frame && Share(end) < 1) is { } last)
        {
            int end = Math.Min(last.To, s.Leaves(id, last.From));
            spot.Blend = Share(end);
            Out(end);
            spot.Own = last.At(1, Placing.None).Part(spot.Blend, Placing.None);
            if (s.StartsAt(id, end) == null && s.At(id, end + Soft - 1) is var then) (spot.MotionFrame, spot.Free) = (then.MotionFrame, then.Free);  // Sora's, where he is after the blend
        }
        float Share(int end) => (s.StartsAt(id, end)?.BlendFrame ?? (s.IsCut(end) ? 0 : Soft)) is > 1 and var soft ? (frame - end + 1f) / soft : 1;
        return spot;
    }

    // This animation from `from` on, and once it's over the loop `then` ("": he holds the last pose), up to `to`, in place
    // of the lines that were there. settle: Settled, for the scene. False: the tool can't play it.
    public static bool Put(SceneLines m, bool face, int from, int to, Clip clip, string then, bool cut, Func<Play, SceneLines, Play> settle)
    {
        Take(m, face, from, to);
        int over = then == "" ? to : Over(clip, from, to, cut);
        m.Plays.Add(new(face, from, over, clip.Path, Placing.None, Placing.None));
        if (over < to) m.Plays.Add(new(face, over, to, then, Placing.None, Placing.None));
        var all = m.Plays.OrderBy(p => p.From).ToArray();
        m.Plays.Clear();
        foreach (var p in all)  // in their order: each goes on from the one before
            if ((p.CloseUp == face ? settle(p, m) : p) is { } settled) m.Plays.Add(settled); else return false;
        return true;
    }
    // The frame at which it goes into a loop: `to` when it loops itself, or lasts until there's no time left for one.
    public static int Over(Clip clip, int from, int to, bool cut) =>
        from + (int)MathF.Ceiling(clip.Frames) + (cut ? 0 : Soft - 1) is var over && (clip.Loops || over > to - Soft) ? to : over;
    public static void Take(SceneLines m, bool face, int from, int to) =>
        m.Plays = m.Plays.Where(p => p.CloseUp != face || p.From < from || p.From >= to).Select(p => p.CloseUp == face && p.From < from && p.To > from ? p with { To = from } : p).ToList();

    // Where a pose has the body, from its place: the root bone, on the ground.
    public static Placing Body(Matrix4x4[] bones) => Body(bones[0]);
    public static Placing Body(Matrix4x4 bone) => new(-bone.M41, bone.M43, 0, -MathF.Atan2(bone.M31, bone.M33) * 180 / MathF.PI);

    // With his body left where it is as this one begins. pose: his bones at a spot. null: he isn't there then, or the tool can't play one of the two.
    public Play Settled(SceneLines others, Scene s, int id, Func<Spot, Matrix4x4[]> pose)
    {
        if (!s.Here(id, From)) return null;
        bool cut = s.IsCut(From) || From == 0 || !s.Here(id, From - 1);
        var spot = cut ? s.At(id, From) : Twin(others, s, id, From - 1);
        if (pose(spot) is not { } now || pose(new() { Motion = Path, Blend = 1 }) is not { } then) return null;
        var walked = spot.Root is { } w ? Body(w) : Placing.None;
        var (here, begins) = ((spot.Own ?? walked).Then(Body(now)), Body(then));
        if (!cut && s.StartsAt(id, From) != null) here = walked.Back.Then(here);  // Sora's place has that walk in it from here on
        float N(float v) => MathF.Round(v, 1) + 0f;
        float turn = here.Turn - begins.Turn;
        return this with { Stands = new(N(here.Side), N(here.Forward), 0, N(turn - 360 * MathF.Round(turn / 360))), Begins = new(N(begins.Side), N(begins.Forward), 0, 0) };
    }
}

// rooms.txt: how much of a scene's memory its own files leave. A scene that runs out of it crashes the game (L2467).
public static class Rooms
{
    static readonly Dictionary<string, int> free = System.IO.File.ReadAllLines(System.IO.Path.Combine(Program.Home, "rooms.txt"))
        .Where(l => !l.StartsWith('#')).Select(l => l.Split(' ')).ToDictionary(w => w[0], w => int.Parse(w[1]));
    // KB left with these lines, each file loaded once and kept until the scene ends.
    public static int Left(string scene, SceneLines m, Func<bool, string> folder) => free.GetValueOrDefault(scene, 2048)
        - m.Plays.DistinctBy(p => (p.CloseUp, p.Path)).Sum(p => ((Clip.Find(folder(p.CloseUp), p.Path)?.Bytes ?? 0) + 0xFFF) / 0x800 * 2);
}

// The scene animations of one model: what a list can offer.
public record Clip(string Folder, string Path, string File, int Bytes, float Frames, bool Loops)
{
    public string Name => Path.Split('/')[^1];
    public string World => Path[4..Path.IndexOf('/')];
    static readonly ConcurrentDictionary<string, Clip[]> all = new(StringComparer.OrdinalIgnoreCase);
    static readonly string[] Roots = new[] { "us", "fm" }.Select(l => System.IO.Path.Combine(Program.Folders.Data, "anm", l)).ToArray();

    // The folders with a scene animation of Sora's, and the one he can stand in for as long as needed.
    public static readonly Dictionary<string, string> Standing = new(StringComparer.OrdinalIgnoreCase)
    {
        ["P_EX100"] = "anm_ex/EEX00001C", ["P_EX120"] = "anm_ex/EEX00001C", ["P_LK100"] = "anm_lk/ELK00001E", ["P_LM100"] = "anm_lm/ELM00001E",
        ["H_EX500"] = "anm_al/EAL10403E", ["H_EX790"] = "anm_tt/ETT70202E", ["H_EX640"] = "anm_lk/ELK00001E", ["H_EX630"] = "anm_lm/ELM90101E",
    };

    public static Clip[] Of(string folder) => all.GetOrAdd(folder, _ => Roots.SelectMany(r => Directory.GetDirectories(r).Select(w => System.IO.Path.Combine(w, folder)).Where(Directory.Exists))
        .SelectMany(d => Directory.GetFiles(d, "E*.anb")).DistinctBy(f => (System.IO.Path.GetFileName(f), System.IO.Path.GetFileName(System.IO.Path.GetDirectoryName(System.IO.Path.GetDirectoryName(f)))))
        .AsParallel().AsOrdered().Select(f =>
        {
            var bytes = System.IO.File.ReadAllBytes(f);
            AnimReader head;
            try { head = new(Bar.Read(new MemoryStream(bytes)).First(e => e.Type == Bar.EntryType.Motion).Stream); }
            catch (Exception) { return null; }  // two of them OpenKH can't read
            var world = System.IO.Path.GetFileName(System.IO.Path.GetDirectoryName(System.IO.Path.GetDirectoryName(f)));
            return new Clip(folder, $"anm_{world}/{System.IO.Path.GetFileNameWithoutExtension(f)}", f, bytes.Length, (head.FrameEnd - head.FrameLoop) * 30 / head.FramePerSecond, head.FrameCount < head.FrameEnd);
        }).Where(c => c != null).OrderBy(c => c.Path).ToArray());
    public static Clip Find(string folder, string path) => Of(folder).FirstOrDefault(c => c.Path == path);
}
