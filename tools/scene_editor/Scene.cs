using System.Numerics;
using System.Reflection;
using OpenKh.Common;
using OpenKh.Kh2;
using static OpenKh.Kh2.Ard.Event;

namespace SceneEditor;

// Where an actor is at a frame, in the script's axes.
public record struct Spot(bool Shown, Vector3 At, float Facing, string Motion, float MotionFrame, bool Loops,
                          int Holder, int Bone, short[] Parts);

// One cutscene of a room file. Everything is worked out from the script for any frame, so the timeline can jump.
public class Scene
{
    public string Room, Entry, Name;  // tt25, 802, tt_event_802
    public int End;
    public readonly Dictionary<int, string> Actors = new();  // the script's id -> model name
    public string InSomeone = "";  // who the automatic Roxas would stand in: a guess from the script's positions only
    List<IEventEntry> script;
    byte[] bytes;

    public override string ToString() => Name;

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
                s.InSomeone = s.Crowded(script);
                found.Add(s);
            }
        }
        return found;
    }

    string Crowded(List<IEventEntry> script)
    {
        var last = new Dictionary<int, Vector3>();
        var hit = new SortedSet<string>();
        foreach (var p in script.OfType<SeqActorPosition>().OrderBy(p => p.Frame))
        {
            last[p.ActorId] = new Vector3(p.PositionX, p.PositionY, p.PositionZ);
            foreach (var sora in script.OfType<SeqActorPosition>().Where(q => q.Frame == p.Frame && IsSora(NameOf(q.ActorId))))
            {
                var twin = Placing.Automatic.Place(new(sora.PositionX, sora.PositionY, sora.PositionZ), sora.RotationY).At;
                foreach (var (id, at) in last)
                {
                    var n = NameOf(id);
                    if (IsSora(n) || IsKeyblade(n) || IsCloseUp(n) || n.StartsWith("W_") || Math.Abs(at.X) + Math.Abs(at.Z) < 1) continue;
                    if (Math.Abs(at.Y - twin.Y) < 100 && Vector2.Distance(new(at.X, at.Z), new(twin.X, twin.Z)) < 60) hit.Add(n);
                }
            }
        }
        return string.Join(" ", hit);
    }

    public string NameOf(int id) => Actors.GetValueOrDefault(id, "?");
    // The folder an actor's animations are filed under: the name its ReadActor gives (ACTOR_SORA: P_EX100).
    public string AnimationFolder(int id) => Script.OfType<ReadAssets>().SelectMany(r => r.Set).OfType<ReadActor>()
        .FirstOrDefault(r => r.ActorId == id)?.Name ?? NameOf(id);
    List<IEventEntry> Script => script ??= Read(new MemoryStream(bytes));

    public Spot At(int id, int frame)
    {
        var play = Script.OfType<SeqPlayAnimation>().Where(p => p.ActorId == id && p.FrameStart <= frame).MaxBy(p => p.FrameStart);
        var leave = Script.OfType<SeqActorLeave>().Where(p => p.ActorId == id && p.Frame <= frame).MaxBy(p => p.Frame);
        if (play == null || leave != null && leave.Frame > play.FrameStart) return default;  // the first play makes it
        var spot = new Spot { Shown = true, Motion = play.Path, Holder = -1 };

        float t = frame - play.FrameStart + play.MotionStartFrame;
        spot.Loops = play.LoopEnd <= play.LoopStart;  // no loop of its own: the motion's
        spot.MotionFrame = spot.Loops || t < play.LoopEnd ? t
            : play.LoopStart + (t - play.LoopStart) % (play.LoopEnd - play.LoopStart);

        var pos = Script.OfType<SeqActorPosition>().Where(p => p.ActorId == id && p.Frame <= frame).MaxBy(p => p.Frame);
        var move = Script.OfType<SeqPosMove>().Where(p => p.PutId == id && p.Frame <= frame).MaxBy(p => p.Frame);
        if (pos != null) (spot.At, spot.Facing) = (new(pos.PositionX, pos.PositionY, pos.PositionZ), pos.RotationY);
        if (move != null && (pos == null || move.Frame >= pos.Frame))
        {
            Vector3 a = new(move.StartPositionX, move.StartPositionY, move.StartPositionZ), b = new(move.EndPositionX, move.EndPositionY, move.EndPositionZ);
            float n = move.Length > 0 ? Math.Min(1f, (frame - move.Frame) / (float)move.Length) : 1;
            (spot.At, spot.Facing) = (Vector3.Lerp(a, b, n), move.RotationY);
        }

        // A hold (type 1): OpenKH's AttachEffectId is the holder, ActorId the held actor.
        var hold = Script.OfType<AttachEffect>().Where(p => p.Type == 1 && p.ActorId == id && p.FrameStart <= frame).MaxBy(p => p.FrameStart);
        if (hold != null) (spot.Holder, spot.Bone) = (hold.AttachEffectId, hold.BoneIndex);
        spot.Parts = Script.OfType<SeqPart>().Where(p => p.PutId == id && p.StartFrame <= frame).MaxBy(p => p.StartFrame)?.Part;
        return spot;
    }

    public bool OnPath(int id) => Script.OfType<SeqSpline>().Any(s => s.PutId == id);
    public IEnumerable<int> CameraCuts() => Script.OfType<SeqCamera>().Select(c => (int)c.FrameStart).Distinct().Order();
    public bool? MapGroup(int group, int frame) => Script.OfType<BgGrupe>().Where(g => g.No == group && g.StartFrame <= frame)
        .MaxBy(g => g.StartFrame) is { } g ? g.Flag != 0 : null;

    static readonly MethodInfo Key = typeof(OpenKh.Game.Events.EventPlayer).GetMethod("GetCameraValue", BindingFlags.NonPublic | BindingFlags.Static);
    public (Vector3 At, Vector3 Look, float Fov)? Camera(int frame)
    {
        var shot = Script.OfType<SeqCamera>().LastOrDefault(c => c.FrameStart <= frame && frame < c.FrameEnd);
        var data = Script.OfType<SetCameraData>().FirstOrDefault(c => c.CameraId == shot?.PutId);
        if (data == null) return null;
        float V(List<CameraKeys> keys) => (float)(double)Key.Invoke(null, new object[] { (frame - shot.FrameStart) / 30.0, keys, null });
        return (new(V(data.PositionX), V(data.PositionY), V(data.PositionZ)), new(V(data.LookAtX), V(data.LookAtY), V(data.LookAtZ)), V(data.FieldOfView));
    }
}
