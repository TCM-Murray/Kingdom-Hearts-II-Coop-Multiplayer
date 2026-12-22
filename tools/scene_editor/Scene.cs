using System.Numerics;
using System.Reflection;
using OpenKh.Common;
using OpenKh.Kh2;
using static OpenKh.Kh2.Ard.Event;

namespace SceneEditor;

// Where an actor is at a frame, in the script's axes. Along: the facing its place was given with, before any Turn.
// Blend: how far the motion has come in, out of Before (the one played until then, where it stopped); 1: all the way.
// Own: what an animation of Roxas's own adds to his place, along the way he faces there (Play); null: nothing.
public record struct Spot(bool Shown, Vector3 At, float Facing, float Along, string Motion, float MotionFrame,
                          float Blend, string Before, float BeforeFrame, int Holder, int Bone, short[] Parts,
                          Placing Own);

// One cutscene of a room file. Everything is worked out from the script for any frame, so the timeline can jump.
public class Scene
{
    public string Room, Entry, Name;  // tt25, 802, tt_event_802
    public int End;
    public readonly Dictionary<int, string> Actors = new();  // the script's id -> model name
    List<IEventEntry> script;
    byte[] bytes;

    public override string ToString() => Name;
    public int World => Array.IndexOf(Constants.WorldIds, Room[..2]);

    // The DLL's lists (cutscene_twin.cpp IsSora, IsKeyblade).
    public static bool IsSora(string n) => n.StartsWith("ACTOR_SORA") || n is "P_EX120" or "H_EX790" or "P_EX100"
        or "H_EX500" or "P_LK100" or "H_EX640" or "P_LM100" or "H_EX630";
    public static bool IsKeyblade(string n) => n.StartsWith("SORA_WEAPON") || n.StartsWith("W_EX010");
    public static bool IsCloseUp(string n) => n.StartsWith("H_") || n == "ACTOR_SORA_H";

    public static List<Scene> All(string ard, Dictionary<int, string> names)
    {
        var found = new List<Scene>();
        foreach (var file in Directory.GetFiles(ard, "*.ard").Order())
        {
            using var f = File.OpenRead(file);
            if (!Bar.IsValid(f)) continue;
            foreach (var e in Bar.Read(f).Where(e => e.Type == Bar.EntryType.Event && e.Stream.Length > 16))
            {
                var s = new Scene { Room = Path.GetFileNameWithoutExtension(file), Entry = e.Name, bytes = e.Stream.ReadAllBytes() };
                List<IEventEntry> script;
                try { script = Read(new MemoryStream(s.bytes)); }
                catch (Exception) { Console.WriteLine($"not read: {s.Room} {s.Entry}"); continue; }
                s.Name = script.OfType<SetProject>().FirstOrDefault()?.Name ?? s.Entry;
                s.End = script.OfType<SetEndFrame>().FirstOrDefault()?.EndFrame ?? 0;
                foreach (var a in script.OfType<SetActor>()) s.Actors[a.ActorId] = names.GetValueOrDefault(a.ObjectEntry, "?");
                if (!s.Actors.Values.Any(IsSora)) continue;  // the DLL leaves these scenes alone
                found.Add(s);
            }
        }
        return found;
    }

    public string NameOf(int id) => Actors.GetValueOrDefault(id, "?");
    // The folder an actor's animations are filed under: the name its ReadActor gives (ACTOR_SORA: P_EX100).
    public string AnimationFolder(int id) => Script.OfType<ReadAssets>().SelectMany(r => r.Set).OfType<ReadActor>()
        .FirstOrDefault(r => r.ActorId == id)?.Name ?? NameOf(id);
    public IEnumerable<string> PathsOfSora() => Script.OfType<SeqSpline>().Where(s => IsSora(NameOf(s.PutId)))
        .Select(s => $"{s.StartFrame}-{s.EndFrame} type {Script.OfType<SplinePoint>().FirstOrDefault(p => p.Id == s.CamOfs)?.Type}");
    // Plain moves of a character that go on over a camera cut.
    public int MovesOverCuts() => Script.OfType<SeqPosMove>().Count(m => CameraCuts().Any(c => c > m.Frame && c < m.Frame + m.Length));
    // A close-up of Sora the script never gives a place: the close-up pick can't put it out of sight.
    public bool ClosesWithoutPlace() => Actors.Any(a => IsSora(a.Value) && IsCloseUp(a.Value) && Script.OfType<SeqPlayAnimation>().Any(p => p.ActorId == a.Key)
        && !Script.OfType<SeqActorPosition>().Any(p => p.ActorId == a.Key) && !Script.OfType<SeqSpline>().Any(p => p.PutId == a.Key) && !Script.OfType<SeqPosMove>().Any(p => p.PutId == a.Key));
    public int Turns() => Script.OfType<Turn>().Count(t => IsSora(NameOf(t.PutId)));
    List<IEventEntry> Script => script ??= Read(new MemoryStream(bytes));
    public static Scene Of(params IEventEntry[] entries) => new() { script = entries.ToList() };  // for the self-test

    SeqPlayAnimation Plays(int id, int frame)  // null: not in the scene then
    {
        var play = Script.OfType<SeqPlayAnimation>().Where(p => p.ActorId == id && p.FrameStart <= frame).MaxBy(p => p.FrameStart);
        var leave = Script.OfType<SeqActorLeave>().Where(p => p.ActorId == id && p.Frame <= frame).MaxBy(p => p.Frame);
        return play == null || leave != null && leave.Frame > play.FrameStart ? null : play;  // the first play makes it
    }

    public bool Here(int id, int frame) => Plays(id, frame) != null;
    public SeqPlayAnimation StartsAt(int id, int frame) => Script.OfType<SeqPlayAnimation>().LastOrDefault(p => p.ActorId == id && p.FrameStart == frame);
    // The first frame after this one at which the actor leaves the scene.
    public int Leaves(int id, int after) => Script.OfType<SeqActorLeave>().Where(l => l.ActorId == id && l.Frame > after).Select(l => (int)l.Frame).DefaultIfEmpty(int.MaxValue).Min();
    public bool IsCut(int frame) => Script.OfType<SeqCamera>().Any(c => c.FrameStart == frame);

    // The motion's frame, as the game counts it (exe+0x3C8A40, exe+0x3C6740, exe+0x2D1C80): a motion that blends in waits
    // at its start until it's all the way in. No loop of the command's own: the motion's (Poser.Wrap).
    public static (float Frame, float Blend) Clock(SeqPlayAnimation play, int frame, bool blends)
    {
        int gone = frame - play.FrameStart, wait = blends && play.BlendFrame > 1 ? play.BlendFrame - 1 : 0;
        float t = Math.Max(0, gone - wait) + play.MotionStartFrame;
        // The command's loop goes by the scene's own count, which starts the whole blend early (one frame behind the motion).
        float over = gone - play.BlendFrame + play.MotionStartFrame - play.LoopEnd;
        if (play.LoopEnd > play.LoopStart && over > 0) t = play.LoopStart + 1 + (over - 1) % (play.LoopEnd - play.LoopStart);
        return (t, gone < wait ? (gone + 1f) / play.BlendFrame : 1);
    }

    public Spot At(int id, int frame)
    {
        if (Plays(id, frame) is not { } play) return default;
        var last = play.BlendFrame > 1 ? Plays(id, play.FrameStart - 1) : null;  // just made: nothing to blend out of
        var spot = new Spot { Shown = true, Motion = play.Path, Holder = -1 };
        (spot.MotionFrame, spot.Blend) = Clock(play, frame, last != null);
        if (spot.Blend < 1) (spot.Before, spot.BeforeFrame) = (last.Path, Clock(last, play.FrameStart - 1, false).Frame);

        Stand(id, frame, ref spot);

        // A hold (type 1): OpenKH's AttachEffectId is the holder, ActorId the held actor.
        var hold = Script.OfType<AttachEffect>().Where(p => p.Type == 1 && p.ActorId == id && p.FrameStart <= frame).MaxBy(p => p.FrameStart);
        if (hold != null) (spot.Holder, spot.Bone) = (hold.AttachEffectId, hold.BoneIndex);
        spot.Parts = Script.OfType<SeqPart>().Where(p => p.PutId == id && p.StartFrame <= frame).MaxBy(p => p.StartFrame)?.Part;
        return spot;
    }

    void Stand(int id, int frame, ref Spot spot)
    {
        var pos = Script.OfType<SeqActorPosition>().Where(p => p.ActorId == id && p.Frame <= frame).MaxBy(p => p.Frame);
        var move = Script.OfType<SeqPosMove>().Where(p => p.PutId == id && p.Frame <= frame).MaxBy(p => p.Frame);
        var path = Script.OfType<SeqSpline>().Where(p => p.PutId == id && p.StartFrame <= frame).MaxBy(p => p.StartFrame);
        int since = -1;
        bool placed = pos != null;
        if (pos != null) (spot.At, spot.Facing, since) = (new(pos.PositionX, pos.PositionY, pos.PositionZ), pos.RotationY, pos.Frame);
        if (move != null && move.Frame >= since)
        {
            placed = false;
            Vector3 a = new(move.StartPositionX, move.StartPositionY, move.StartPositionZ), b = new(move.EndPositionX, move.EndPositionY, move.EndPositionZ);
            float n = move.Length > 0 ? Math.Min(1f, (frame - move.Frame) / (float)move.Length) : 1;
            (spot.At, spot.Facing, since) = (Vector3.Lerp(a, b, n), move.RotationY, move.Frame);
        }
        // While a path runs it wins over everything, every frame; after it, its last place holds until the next command.
        if (path != null && (frame <= path.EndFrame || path.EndFrame >= since) && OnPath(path, Math.Min(frame, path.EndFrame)) is { } on)
            (spot.At, spot.Facing, since, placed) = (on.At, on.Facing, Math.Min(frame, path.EndFrame), false);
        spot.Along = spot.Facing;
        // The game's Turn (exe+0x2D17B0): to 180 - End, in Frame frames; Type 0 always turns up, 1 always down, else the plain way.
        // A place command doesn't stop one that runs: it goes on from the facing it began with (F1539).
        foreach (var t in Script.OfType<Turn>().Where(t => t.PutId == id && t.StartFrame <= frame && (t.StartFrame >= since || placed && t.StartFrame + t.Frame > since)).OrderBy(t => t.StartFrame))
        {
            var began = spot;
            if (t.StartFrame < since) Stand(id, t.StartFrame - 1, ref began);
            float from = Round(began.Facing), by = Round(180 - t.End) - from;
            if (t.Type == 0 && by < 0) by += 360;
            if (t.Type == 1 && by > 0) by -= 360;
            spot.Facing = from + by * (t.Frame > 0 ? Math.Min(1f, (frame - t.StartFrame + 1f) / t.Frame) : 1);
        }
    }
    static float Round(float degrees) => degrees - 360 * MathF.Floor((degrees + 180) / 360);  // -180 to 180

    // A path as the game walks it (exe+0x2D7850): the keys give the share of its length in percent, walked in chords of
    // 1/40 of a segment; it faces along the chord. The path's y and z are the camera's, the opposite of an actor's.
    (Vector3 At, float Facing)? OnPath(SeqSpline s, int frame)
    {
        var keys = Script.OfType<SplineDataEnc>().FirstOrDefault(k => k.PutId == s.CamOfs);
        var line = Script.OfType<SplinePoint>().FirstOrDefault(p => p.Id == s.CamOfs);
        if (keys == null || line == null) return null;
        float want = Math.Clamp(Value(keys.Keys, frame - s.StartFrame), 0, 100) / 100 * line.SplineLng;
        int n = line.Points.Count, first = line.Type == 1 ? 0 : 1, end = line.Type == 1 ? n - 1 : n - 2;
        for (int i = first; i < end; ++i)
        {
            float gone = line.Points[i].Lng;
            if (gone > want || want > line.Points[i + 1].Lng) continue;
            var a = Curve(line, i, 0);
            for (int k = 1; k <= 40; ++k)
            {
                var b = Curve(line, i, k / 40f);
                float chord = Vector3.Distance(a, b);
                if (want < gone + chord || k == 40)
                {
                    var at = Vector3.Lerp(a, b, chord > 0 ? Math.Clamp((want - gone) / chord, 0, 1) : 0);
                    return (new(at.X, -at.Y, -at.Z), 180 - MathF.Atan2(b.X - a.X, b.Z - a.Z) * 180 / MathF.PI);
                }
                (a, gone) = (b, gone + chord);
            }
        }
        return null;  // the game leaves the actor where it is
    }

    static Vector3 Curve(SplinePoint line, int i, float t)
    {
        var p = line.Points;
        SplinePoint.Point P(int k) => p[(k + p.Count) % p.Count];
        Vector3 V(int k) => new(P(k).PositionX, P(k).PositionY, P(k).PositionZ);
        Vector3 a = V(i), b = V(i + 1);
        if (line.Type == 0) return Vector3.Lerp(a, b, t);
        float t2 = t * t, t3 = t2 * t;
        if (line.Type == 2)  // a uniform B-spline
            return (V(i - 1) * (1 - 3 * t + 3 * t2 - t3) + a * (4 - 6 * t2 + 3 * t3) + b * (1 + 3 * t + 3 * t2 - 3 * t3) + V(i + 2) * t3) / 6;
        var (m, n) = line.Type == 1  // handles, or the neighbours' line (Catmull-Rom)
            ? ((new Vector3(P(i).RightX, P(i).RightY, P(i).RightZ) - a) * 3, (b - new Vector3(P(i + 1).LeftX, P(i + 1).LeftY, P(i + 1).LeftZ)) * 3)
            : ((b - V(i - 1)) / 2, (V(i + 2) - a) / 2);
        return a * (2 * t3 - 3 * t2 + 1) + m * (t3 - 2 * t2 + t) + b * (3 * t2 - 2 * t3) + n * (t3 - t2);
    }

    public IEnumerable<int> CameraCuts() => Script.OfType<SeqCamera>().Select(c => (int)c.FrameStart).Distinct().Order();
    public IEnumerable<(int From, int To)> Shots()
    {
        var cuts = CameraCuts().Append(0).Append(End).Distinct().Order().ToArray();
        return cuts.Zip(cuts.Skip(1));
    }
    public bool? MapGroup(int group, int frame) => Script.OfType<BgGrupe>().Where(g => g.No == group && g.StartFrame <= frame)
        .MaxBy(g => g.StartFrame) is { } g ? g.Flag != 0 : null;

    static readonly MethodInfo Key = typeof(OpenKh.Game.Events.EventPlayer).GetMethod("GetCameraValue", BindingFlags.NonPublic | BindingFlags.Static);
    // Until a shot's first key its value holds (keys count 512ths of a second): OpenKH draws the curve on backwards from it.
    public static float Value(List<CameraKeys> keys, int frame) => keys.Count > 1 && (frame / 30.0 + 1 / 60.0) * 512 < keys[0].KeyFrame ? keys[0].Value
        : (float)(double)Key.Invoke(null, new object[] { frame / 30.0, keys, null });
    public (Vector3 At, Vector3 Look, float Fov)? Camera(int frame)
    {
        var shot = Script.OfType<SeqCamera>().LastOrDefault(c => c.FrameStart <= frame && frame < c.FrameEnd);
        var data = Script.OfType<SetCameraData>().FirstOrDefault(c => c.CameraId == shot?.PutId);
        if (data == null) return null;
        float V(List<CameraKeys> keys) => Value(keys, frame - shot.FrameStart);
        return (new(V(data.PositionX), V(data.PositionY), V(data.PositionZ)), new(V(data.LookAtX), V(data.LookAtY), V(data.LookAtZ)), V(data.FieldOfView));
    }
}
