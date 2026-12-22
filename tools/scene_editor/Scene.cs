using System.Collections.Concurrent;
using System.Numerics;
using System.Reflection;
using OpenKh.Common;
using OpenKh.Kh2;
using static OpenKh.Kh2.Ard.Event;

namespace SceneEditor;

// Where an actor is at a frame, in the script's axes. Along: the facing its place was given with, before any Turn.
// Blend: how far the motion has come in, out of Before (the one played until then, where it stopped); 1: all the way.
// Own: what an animation of Roxas's own adds to his place, along the way he faces there (Play); null: nothing.
// Walk: how far his walks have carried him since the script last put him somewhere; Facing has their turns too. Root: the
// part of it that the motion he's in has so far; Free, BeforeFree: the walk to take out of the two poses (Root). Ground: the
// map's floor, while he follows it; null: the script's height.
public record struct Spot(bool Shown, Vector3 At, float Facing, float Along, string Motion, float MotionFrame,
                          float Blend, string Before, float BeforeFrame, int Holder, int Bone, short[] Parts,
                          Placing Own, Vector3 Walk, Matrix4x4? Root, Matrix4x4? Free, Matrix4x4? BeforeFree, Ground Ground);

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

    // An actor's own commands: his walks ask for them at every frame of the scene.
    readonly ConcurrentDictionary<int, IEventEntry[]> own = new();
    IEventEntry[] Own(int id) => own.GetOrAdd(id, _ => Script.Where(e => id == e switch
    {
        SeqPlayAnimation p => p.ActorId,
        SeqActorLeave l => l.ActorId,
        SeqActorPosition p => p.ActorId,
        SeqPosMove m => m.PutId,
        SeqSpline s => s.PutId,
        Turn n => n.PutId,
        SeqBgcol b => b.PutId,
        _ => int.MinValue,
    }).ToArray());

    SeqPlayAnimation Plays(int id, int frame)  // null: not in the scene then
    {
        var play = Own(id).OfType<SeqPlayAnimation>().Where(p => p.ActorId == id && p.FrameStart <= frame).MaxBy(p => p.FrameStart);
        var leave = Own(id).OfType<SeqActorLeave>().Where(p => p.ActorId == id && p.Frame <= frame).MaxBy(p => p.Frame);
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

        var script = Stand(id, frame, ref spot);
        spot.Ground = GroundOf(id, frame, script.Said, script.Held);
        if (Walks(id) is { } walks)
        {
            var (way, turn) = walks[Math.Min(frame, walks.Length - 1)];
            (spot.Walk, spot.Facing) = (way, spot.Facing + turn);
            var folder = AnimationFolder(id);
            spot.Free = SceneEditor.Root.Of(folder, play.Path)?.At(spot.MotionFrame);
            if (spot.Blend >= 1) spot.Root = spot.Free;
            else spot.BeforeFree = SceneEditor.Root.Of(folder, spot.Before)?.At(spot.BeforeFrame);
        }

        // A hold (type 1): OpenKH's AttachEffectId is the holder, ActorId the held actor.
        var hold = Script.OfType<AttachEffect>().Where(p => p.Type == 1 && p.ActorId == id && p.FrameStart <= frame).MaxBy(p => p.FrameStart);
        if (hold != null) (spot.Holder, spot.Bone) = (hold.AttachEffectId, hold.BoneIndex);
        spot.Parts = Script.OfType<SeqPart>().Where(p => p.PutId == id && p.StartFrame <= frame).MaxBy(p => p.StartFrame)?.Part;
        return spot;
    }

    // The game makes an actor with the floor off; a scene switches it on and off (SeqBgcol, F1544). Off again, he keeps the
    // height he has until the script puts him somewhere.
    Ground GroundOf(int id, int frame, int said, bool held)
    {
        int left = Own(id).OfType<SeqActorLeave>().Where(l => l.Frame <= frame).Select(l => (int)l.Frame).DefaultIfEmpty(-1).Max();
        var switches = Own(id).OfType<SeqBgcol>().Where(b => b.StartFrame <= frame && b.StartFrame >= left).OrderBy(b => b.StartFrame).ToArray();
        return switches.Length > 0 && (switches[^1].Flag != 0 || switches[^1].StartFrame > said && switches.Any(b => b.Flag != 0))
            ? Ground.Of(Room, NameOf(id), held) : null;
    }

    // An actor's walks, summed frame by frame as the game does it (exe+0x3C6740, exe+0x3C8520, exe+0x3B7CA0): a motion adds
    // nothing while it blends in, then its whole way so far, then each step. null: none of his motions walks. shortcut: on a
    // hill Roxas's steps are Sora's, not his own slope's (a few units over a long walk); sum his apart if a scene shows it.
    readonly ConcurrentDictionary<int, (Vector3 Way, float Turn)[]> walks = new();
    (Vector3 Way, float Turn)[] Walks(int id) => walks.GetOrAdd(id, _ =>
    {
        var folder = AnimationFolder(id);
        if (!Own(id).OfType<SeqPlayAnimation>().Any(p => Root.Of(folder, p.Path) != null)) return null;
        var found = new (Vector3 Way, float Turn)[End + 2];
        SeqPlayAnimation play = null;
        (Vector3 Way, float Turn) sum = default, was = default;  // his, and the motion's at the last frame
        Vector3 began = default;
        bool blends = false;
        int said = -1, turning = -1;
        float clock = 0, before = 0;  // before: the turn he had as the script's Turn began
        for (int f = 0; f < found.Length; ++f)
        {
            if (Plays(id, f) is not { } now) { (play, sum) = (null, default); continue; }
            var spot = new Spot();
            var script = Stand(id, f, ref spot);
            if (script.Said != said) (said, sum, began) = (script.Said, default, default);
            if (now != play) (play, was, began, clock, blends) = (now, default, sum.Way, 0, now.BlendFrame > 1 && Plays(id, now.FrameStart - 1) != null);
            var (t, blend) = Clock(now, f, blends);
            if (t < clock) (sum.Way, was) = (began, default);  // the command's own loop puts him back where he began it (L2470)
            clock = t;
            var root = blend < 1 ? null : Root.Of(folder, now.Path);
            var gone = root?.Gone(t) ?? default;
            sum.Turn -= (gone.Turn - was.Turn) * 180 / MathF.PI;
            if (script.Turn is { } turn)  // it sets the facing, whatever the walk does
            {
                if (turn.Start != turning) (turning, before) = (turn.Start, sum.Turn);
                sum.Turn = before * (1 - turn.Share);
            }
            float facing = spot.Facing + sum.Turn + (root == null ? 0 : -Play.Body(root.At(t)).Turn);  // as the motion began
            var step = Vector3.Transform(gone.Way - was.Way, Matrix4x4.CreateRotationY((180 - facing) * MathF.PI / 180));
            var by = new Vector3(step.X, -step.Y, -step.Z);
            var ground = GroundOf(id, f, script.Said, script.Held);
            if (ground?.Under(spot.At + sum.Way) is { Normal: var up } && by - up * Vector3.Dot(by, up) is var along && along.LengthSquared() > 0)
                by = Vector3.Normalize(along) * by.Length();  // a step is as long up a hill, so shorter on the map
            sum.Way = script.Held ? default : sum.Way + by;
            if (ground != null) sum.Way.Y = ground.Put(spot.At + sum.Way).Y - spot.At.Y;
            was = gone;
            found[f] = sum;
        }
        return found;
    });

    // Said: the frame of the script's last word on his place. Held: it puts him there in this very frame. Turn: one that runs.
    (int Said, bool Held, (int Start, float Share)? Turn) Stand(int id, int frame, ref Spot spot)
    {
        var pos = Own(id).OfType<SeqActorPosition>().Where(p => p.ActorId == id && p.Frame <= frame).MaxBy(p => p.Frame);
        var move = Own(id).OfType<SeqPosMove>().Where(p => p.PutId == id && p.Frame <= frame).MaxBy(p => p.Frame);
        var path = Own(id).OfType<SeqSpline>().Where(p => p.PutId == id && p.StartFrame <= frame).MaxBy(p => p.StartFrame);
        int since = -1;
        bool placed = pos != null, held = false;
        (int, float)? turning = null;
        if (pos != null) (spot.At, spot.Facing, since) = (new(pos.PositionX, pos.PositionY, pos.PositionZ), pos.RotationY, pos.Frame);
        if (move != null && move.Frame >= since)
        {
            placed = false;
            Vector3 a = new(move.StartPositionX, move.StartPositionY, move.StartPositionZ), b = new(move.EndPositionX, move.EndPositionY, move.EndPositionZ);
            float n = move.Length > 0 ? Math.Min(1f, (frame - move.Frame) / (float)move.Length) : 1;
            (spot.At, spot.Facing, since, held) = (Vector3.Lerp(a, b, n), move.RotationY, move.Frame, frame <= move.Frame + move.Length);
        }
        // While a path runs it wins over everything, every frame; after it, its last place holds until the next command.
        if (path != null && (frame <= path.EndFrame || path.EndFrame >= since) && OnPath(path, Math.Min(frame, path.EndFrame)) is { } on)
            (spot.At, spot.Facing, since, placed, held) = (on.At, on.Facing, Math.Min(frame, path.EndFrame), false, frame <= path.EndFrame);
        spot.Along = spot.Facing;
        // The game's Turn (exe+0x2D17B0): to 180 - End, in Frame frames; Type 0 always turns up, 1 always down, else the plain way.
        // A place command doesn't stop one that runs: it goes on from the facing it began with (F1539).
        foreach (var t in Own(id).OfType<Turn>().Where(t => t.PutId == id && t.StartFrame <= frame && (t.StartFrame >= since || placed && t.StartFrame + t.Frame > since)).OrderBy(t => t.StartFrame))
        {
            var began = spot;
            if (t.StartFrame < since) Stand(id, t.StartFrame - 1, ref began);
            float from = Round(began.Facing), by = Round(180 - t.End) - from;
            if (t.Type == 0 && by < 0) by += 360;
            if (t.Type == 1 && by > 0) by -= 360;
            float share = t.Frame > 0 ? Math.Min(1f, (frame - t.StartFrame + 1f) / t.Frame) : 1;
            spot.Facing = from + by * share;
            if (frame < t.StartFrame + Math.Max(1, (int)t.Frame)) turning = (t.StartFrame, share);
        }
        return (since, held, turning);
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
