using System.Collections.Concurrent;
using System.Numerics;
using System.Reflection;
using Microsoft.Xna.Framework;
using Microsoft.Xna.Framework.Graphics;
using OpenKh.Common;
using OpenKh.Engine.Parsers;
using OpenKh.Game;
using OpenKh.Game.Entities;
using OpenKh.Game.Field;
using OpenKh.Game.Infrastructure;
using OpenKh.Game.States;
using OpenKh.Kh2;
using Color = Microsoft.Xna.Framework.Color;
using MeshGroup = OpenKh.Engine.MonoGame.MeshGroup;
using Vector2 = System.Numerics.Vector2;
using Vector3 = System.Numerics.Vector3;
using Vector4 = System.Numerics.Vector4;

namespace SceneEditor;

// OpenKH's game window, showing one scene at one frame. Its engine loads and draws; where everyone stands, their poses
// and what is hidden come from here. (Its own EventPlayer skips frame 0, heights, holds and parts, and doesn't solve legs.)
public class Stage : OpenKhGame
{
    const BindingFlags Hidden = BindingFlags.NonPublic | BindingFlags.Instance;
    const int TwinIds = 1000;  // the twin of actor n is n + 1000 here

    Poser poser;
    readonly Dictionary<int, int[]> parts = new();  // per mesh of an actor: its part number
    MapState state;
    Kh2Field field;
    Kernel kernel;
    Dictionary<int, ObjectEntity> actors;
    List<MeshDescriptor> map;
    List<(int Group, HashSet<int> Meshes)> groups;
    string room;

    public bool OffScreen;  // for --shot and --scan
    public Scene Scene;
    public int Frame;
    public SceneLines Moves = new();
    public bool FreeCamera;
    Vector3 eye;
    float yaw, pitch;
    public Action BeforeFrame = () => { };        // before each frame
    public Action<Stage> Drawn = _ => { };  // after each frame

    // Where an actor drawn here is: Roxas can have an animation of his own.
    Spot SpotOf(Scene scene, SceneLines moves, int id, int frame) => id >= TwinIds && Scene.IsSora(scene.NameOf(id - TwinIds))
        ? Play.Twin(moves, scene, id - TwinIds, frame) : scene.At(id % TwinIds, frame);

    static T Get<T>(object o, Type t, string field) => (T)t.GetField(field, Hidden).GetValue(o);

    static OpenKhGameStartup Startup()
    {
        var o = new OpenKhGameStartup();
        void Set(string name, object value) => typeof(OpenKhGameStartup).GetProperty(name).GetSetMethod(true).Invoke(o, new[] { value });
        Set("ContentPath", Program.Folders.Data);
        Set("ModPath", Program.Folders.Mod);  // the last Build: Roxas's models and rows
        Set("InitialState", 1);
        Set("InitialMap", 2);
        Set("InitialPlace", 25);
        return o;
    }

    public Stage() : base(Startup()) => Content.RootDirectory = Path.Combine(Program.Engine, "Content");

    protected override void Initialize()
    {
        base.Initialize();
        Window.Title = "Cutscene stage";
        // 60 pictures a second at most; a late one is dropped, not worked out again to catch up.
        MaxElapsedTime = TargetElapsedTime;
        InactiveSleepTime = TimeSpan.Zero;  // or every picture waits 20 ms while the panel is in front, as after a click on Play
        var screen = (GraphicsDeviceManager)Services.GetService(typeof(IGraphicsDeviceManager));
        screen.SynchronizeWithVerticalRetrace = false;
        screen.ApplyChanges();
        if (OffScreen) Window.Position = new(-20000, 0);
        state = Get<MapState>(this, typeof(OpenKhGame), "state");
        field = (Kh2Field)state.Field;
        kernel = state.Kernel;
        poser = new(kernel.DataContent) { Motions = 3 };
        actors = Get<Dictionary<int, ObjectEntity>>(field, typeof(Kh2Field), "_actorIds");
        field.RemoveAllActors();
        typeof(Kh2Field).GetField("_isFading", Hidden).SetValue(field, false);
    }

    int ObjectOf(string model) => (int?)kernel.ObjEntries.FirstOrDefault(o => o.ModelName == model)?.ObjectId ?? -1;

    // The model an actor wears here. The base form always: a scene's Sora takes the player's form in the game.
    int Wears(string model, bool twin)
    {
        if (model.StartsWith("ACTOR_SORA"))
        {
            bool closeUp = model == "ACTOR_SORA_H";
            int id = kernel.GetRealObjectId(closeUp ? 0x23C : 0x23B);  // the world's costume
            var name = kernel.ObjEntries.FirstOrDefault(o => o.ObjectId == id)?.ModelName ?? "";
            string plain = closeUp ? "H_EX500" : "P_EX100";
            model = name.StartsWith(plain) || name.StartsWith("P_L") || name is "H_EX640" or "H_EX630" ? name : plain;  // Twilight Town's row is the prologue's Roxas
        }
        int own = ObjectOf(model), roxas = twin ? ObjectOf(model + "_RX") : -1;
        return roxas >= 0 ? roxas : own;
    }

    public void Load(Scene scene)
    {
        Scene = null;
        ahead?.Wait();
        poser.Clear();
        parts.Clear();
        if (room != scene.Room)
        {
            state.LoadPlace(Array.IndexOf(Constants.WorldIds, scene.Room[..2]), int.Parse(scene.Room[2..]), 0);
            room = scene.Room;
            LoadGroups();
        }
        field.RemoveAllActors();
        foreach (var (id, model) in scene.Actors)
        {
            Add(id, Wears(model, false));
            if (Scene.IsSora(model) || Scene.IsKeyblade(model)) Add(id + TwinIds, Wears(model, true));
        }
        Scene = scene;
    }

    void Add(int id, int obj)
    {
        if (obj < 0) return;
        try { field.AddActor(id, obj); }
        catch (Exception e) { Console.WriteLine($"actor {id} not shown: {e.Message}"); actors.Remove(id); return; }
        var a = actors[id];
        a.Motion = null;  // the poses are ours
        a.IsVisible = false;
        if (a.Model == null) return;
        using var s = poser.Open($"obj/{a.ObjectName}.mdlx");
        var mdlx = Bar.Read(s).First(e => e.Type == Bar.EntryType.Model).Stream;
        // A chain's part number: bits 6-10 of its attributes (OpenKH ModelSkeletal); a mesh per DmaVif, in order.
        parts[id] = Mdlx.Read(mdlx).SubModels.First().DmaChains.SelectMany(c => c.DmaVifs.Select(_ => (c.RenderFlags >> 6) & 31)).ToArray();
    }

    public string WearsName(string model)
    {
        int id = Wears(model, false);
        return kernel.ObjEntries.FirstOrDefault(o => o.ObjectId == id)?.ModelName ?? model;
    }
    public Checker Check(Scene scene)
    {
        kernel.World = Array.IndexOf(Constants.WorldIds, scene.Room[..2]);  // for the world's costume
        return new(scene, new Poser(kernel.DataContent) { Quiet = true }, WearsName);
    }

    // A wall between two places (at the chest), or no floor within a step of the first one's height. Against the drawn room.
    public bool Blocked(Vector3 from, Vector3 to)
    {
        var (chest, down) = (new Vector3(0, 80, 0), new Vector3(0, -120, 0));
        bool floor = false;
        foreach (var m in map)
            for (int i = 0; i + 2 < m.Indices.Length; i += 3)
            {
                Vector3 V(int k) { var v = m.Vertices[m.Indices[i + k]]; return new(v.X, v.Y, v.Z); }
                Vector3 a = V(0), b = V(1), c = V(2);
                if (Math.Min(a.X, Math.Min(b.X, c.X)) > Math.Max(from.X, to.X) || Math.Max(a.X, Math.Max(b.X, c.X)) < Math.Min(from.X, to.X)
                    || Math.Min(a.Z, Math.Min(b.Z, c.Z)) > Math.Max(from.Z, to.Z) || Math.Max(a.Z, Math.Max(b.Z, c.Z)) < Math.Min(from.Z, to.Z)) continue;
                if (Crosses(from + chest, to - from, a, b, c)) return true;
                floor = floor || Crosses(to + chest, down, a, b, c);
            }
        return !floor;
    }
    static bool Crosses(Vector3 at, Vector3 way, Vector3 a, Vector3 b, Vector3 c)  // Möller-Trumbore, both sides
    {
        Vector3 e = b - a, f = c - a, p = Vector3.Cross(way, f), t = at - a, q = Vector3.Cross(t, e);
        float d = Vector3.Dot(e, p);
        if (Math.Abs(d) < 1e-6f) return false;
        float u = Vector3.Dot(t, p) / d, v = Vector3.Dot(way, q) / d, n = Vector3.Dot(f, q) / d;
        return u >= 0 && v >= 0 && u + v <= 1 && n is >= 0 and <= 1;
    }

    void LoadGroups()
    {
        var m = Get<object>(field, typeof(Kh2Field), "_map");
        map = Get<MeshGroup>(m, typeof(Kh2Map), "_mapMeshGroup").MeshDescriptors;
        groups = new();
        using var s = kernel.DataContent.FileOpen(kernel.GetMapFileName(kernel.World, kernel.Area));
        var bar = Bar.Read(s);
        var model = bar.FirstOrDefault(e => e.Name == "MAP" && e.Type == Bar.EntryType.Model);
        var tree = ((Kh2Map)m).DrawOctalTree;
        if (model == null || tree == null) return;
        var chunks = Mdlx.Read(model.Stream).ModelBackground.vifPacketRenderingGroup;
        for (int i = 0; i < tree.Entry2List.Count && i < chunks.Count; ++i)
            groups.Add(((int)(tree.Entry2List[i].Flags >> 8) & 0xFF, chunks[i].Select(c => (int)c).ToHashSet()));
    }

    // Who a line's name means, as in the DLL: the twin, the scene's own Sora, or the model. A held Keyblade goes with its
    // hand. null: not shown (hidden, or the close-up pick).
    Placing MoveFor(int id, bool held)
    {
        bool twin = id >= TwinIds;
        var model = Scene.NameOf(id % TwinIds);
        if (held && Scene.IsKeyblade(model)) return Placing.None;
        return twin || Scene.IsSora(model) || Scene.IsKeyblade(model) ? Moves.OfSora(twin, model, Frame) : Moves.Shown(model, Frame);
    }

    public readonly ConcurrentDictionary<string, bool> Stiff = new();  // who is drawn in the model's own pose: no animation (Poser.Bones)
    void Pose()
    {
        Stiff.Clear();
        // All at once: working the poses out one by one took most of a frame.
        Parallel.ForEach(actors, actor =>
        {
            var (id, a) = actor;
            var spot = SpotOf(Scene, Moves, id, Frame);
            a.IsVisible = spot.Shown && a.Model != null;
            var move = MoveFor(id, spot.Holder >= 0);
            a.IsVisible = a.IsVisible && move != null;
            if (!a.IsVisible) return;
            var (at, facing) = move.Place(spot);
            a.Position = new(at.X, -at.Y, -at.Z);  // the script's axes, turned half around x
            a.Rotation = new(spot.Ground?.Tilt(at, facing) ?? 0, (180 - facing) * MathF.PI / 180, 0);  // the facing: checked against the game, tt_event_802
            var bones = poser.Bones(id, a.ObjectName, Scene.AnimationFolder(id % TwinIds), spot);
            if (bones == null && Named(id) is { Length: > 0 } name) Stiff[name] = true;
            bones ??= a.Model.InitialPose;
            a.Model.ApplyMotion(move.Mirror ? bones.Select(b => b * Mirror).ToArray() : bones);
            if (move.Mirror) TurnOut(a);
            if (spot.Parts != null)
            {
                var shown = spot.Parts.Select(p => (int)p).ToHashSet();  // SeqPart lists the parts shown (L72)
                for (int i = 0; i < a.Model.MeshDescriptors.Count; ++i)
                    if (!shown.Contains(parts[id][i])) a.Model.MeshDescriptors[i] = Nothing;
            }
        });
        foreach (var (id, a) in actors)  // after everyone's pose: what a hand holds
        {
            var spot = Scene.At(id % TwinIds, Frame);
            if (!a.IsVisible || spot.Holder < 0) continue;
            int with = id >= TwinIds && actors.ContainsKey(spot.Holder + TwinIds) ? spot.Holder + TwinIds : spot.Holder;
            if (!actors.TryGetValue(with, out var holder) || !holder.IsVisible || spot.Bone >= holder.Model.CurrentPose.Length) { a.IsVisible = false; continue; }
            var hand = holder.Model.CurrentPose[spot.Bone];
            a.Model.ApplyMotion(a.Model.CurrentPose.Select(b => b * hand).ToArray());
            if (hand.GetDeterminant() < 0) TurnOut(a);
            (a.Position, a.Rotation) = (holder.Position, holder.Rotation);
        }
        var hidden = groups.Where(g => Scene.MapGroup(g.Group, Frame) == false).SelectMany(g => g.Meshes).ToHashSet();
        var drawn = Get<MeshGroup>(Get<object>(field, typeof(Kh2Field), "_map"), typeof(Kh2Map), "_mapMeshGroup");
        drawn.MeshDescriptors = hidden.Count == 0 ? map : map.Where((_, i) => !hidden.Contains(i)).ToList();
    }
    // While it plays, or once it has stood still for a moment: the poses of the next frames, worked out in the
    // background, new motions' slow start included.
    const int Next = 20;
    public bool Playing;
    Task ahead;
    int still, stillAt;
    void LookAhead()
    {
        still = Frame == stillAt ? still + 1 : 0;
        stillAt = Frame;
        if (!Playing && still != 20 || ahead is { IsCompleted: false }) return;
        var (scene, moves, from) = (Scene, Moves.Copy(), Frame);
        var cast = actors.Where(a => a.Value.Model != null).Select(a => (Id: a.Key, Model: a.Value.ObjectName)).ToArray();
        ahead = Task.Run(() =>
        {
            for (int frame = from + 1; frame <= from + Next && frame < scene.End; ++frame)
                Parallel.ForEach(cast, new() { MaxDegreeOfParallelism = Math.Max(1, Environment.ProcessorCount / 2) }, a =>
                {
                    var spot = SpotOf(scene, moves, a.Id, frame);
                    try { if (spot.Shown) poser.Bones(a.Id, a.Model, scene.AnimationFolder(a.Id % TwinIds), spot); }
                    catch (Exception) { }  // Pose meets the same one when it gets there
                });
        });
    }

    public static readonly Matrix4x4 Mirror = Matrix4x4.CreateScale(-1, 1, 1);  // a model's left and right
    // A mirrored model's triangles face inwards: turns them round.
    static void TurnOut(ObjectEntity a)
    {
        var meshes = a.Model.MeshDescriptors;
        for (int i = 0; i < meshes.Count; ++i)
        {
            var m = meshes[i];
            meshes[i] = new() { Vertices = m.Vertices, Indices = m.Indices.Reverse().ToArray(), TextureIndex = m.TextureIndex, IsOpaque = m.IsOpaque, VertexBoneWeights = m.VertexBoneWeights };
        }
    }
    static readonly MeshDescriptor Nothing = new() { Vertices = Array.Empty<PositionColoredTextured>(), Indices = Array.Empty<int>() };

    OpenKh.Engine.Camera View => Get<OpenKh.Engine.Camera>(state, typeof(MapState), "_camera");

    void Look()
    {
        var shot = Scene.Camera(Frame);
        if (!FreeCamera && shot is { } c)
        {
            field.SetCamera(c.At, c.Look, c.Fov, 0);
            eye = c.At;
            var d = c.Look - c.At;
            (yaw, pitch) = (MathF.Atan2(d.X, d.Z), MathF.Atan2(d.Y, new Vector2(d.X, d.Z).Length()));
        }
        else
            field.SetCamera(eye, eye + Ahead(), 45, 0);
        View.IsEventMode = true;
    }
    Vector3 Ahead() => new(MathF.Sin(yaw) * MathF.Cos(pitch), MathF.Sin(pitch), MathF.Cos(yaw) * MathF.Cos(pitch));

    // Free camera: right to the camera's right, units and degrees.
    public void Fly(float ahead, float right, float up, float turn, float tilt)
    {
        yaw -= turn * MathF.PI / 180;
        pitch = Math.Clamp(pitch + tilt * MathF.PI / 180, -1.5f, 1.5f);
        eye += Ahead() * ahead + new Vector3(-MathF.Cos(yaw), 0, MathF.Sin(yaw)) * right + new Vector3(0, up, 0);
    }

    protected override void Update(GameTime time)  // OpenKH's own (pad menu, field party) stays off
    {
        BeforeFrame();
        if (Scene == null) return;
        Pose();
        LookAhead();
        Look();
    }

    protected override void Draw(GameTime time)
    {
        if (Scene == null) { GraphicsDevice.Clear(Color.Black); return; }
        base.Draw(time);
        Mark();
        Drawn(this);
    }

    // The actors a line moves: the twin, the scene's own Sora, or everyone with that model.
    IEnumerable<ObjectEntity> Of(string who) => actors.Where(a => a.Value.IsVisible && Named(a.Key) == who).Select(a => a.Value);
    string Named(int id)
    {
        var model = Scene.NameOf(id % TwinIds);
        if (Scene.IsKeyblade(model) || model.StartsWith("W_") || model.Contains("WEAPON")) return "";
        return id >= TwinIds ? "roxas" : Scene.IsSora(model) ? "sora" : model;
    }
    static Vector3 Place(ObjectEntity a) => new(a.Position.X, a.Position.Y, a.Position.Z);

    // The selected character: a ring on the ground, a line the way it faces and one above its head.
    public string Marked = "";
    BasicEffect lines;
    void Mark()
    {
        if (Marked == "") return;  // a prop's name is "" too
        var points = new List<VertexPositionColor>();
        var see = View.World * View.Projection;
        void Line(Vector3 a, Vector3 b)
        {
            var (p, q) = (Vector4.Transform(new Vector4(a, 1), see), Vector4.Transform(new Vector4(b, 1), see));
            if (p.W < 1 || q.W < 1) return;
            foreach (var v in new[] { p, q }) points.Add(new(new(v.X / v.W, v.Y / v.W, 0), Color.Yellow));
        }
        foreach (var a in Of(Marked))
        {
            var at = Place(a);
            float r = a.Rotation.Y;
            Vector3 Ring(float way, float far) => at + new Vector3(MathF.Sin(way) * far, 2, MathF.Cos(way) * far);
            for (int i = 0; i < 24; ++i) Line(Ring(i * MathF.Tau / 24, 40), Ring((i + 1) * MathF.Tau / 24, 40));
            Line(Ring(r, 40), Ring(r, 80));
            Line(at + new Vector3(0, 190, 0), at + new Vector3(0, 230, 0));
        }
        if (points.Count == 0) return;
        lines ??= new BasicEffect(GraphicsDevice) { VertexColorEnabled = true };
        var (depth, blend, cull) = (GraphicsDevice.DepthStencilState, GraphicsDevice.BlendState, GraphicsDevice.RasterizerState);
        (GraphicsDevice.DepthStencilState, GraphicsDevice.BlendState, GraphicsDevice.RasterizerState) = (DepthStencilState.None, BlendState.Opaque, RasterizerState.CullNone);
        lines.CurrentTechnique.Passes[0].Apply();
        GraphicsDevice.DrawUserPrimitives(PrimitiveType.LineList, points.ToArray(), 0, points.Count / 2);
        (GraphicsDevice.DepthStencilState, GraphicsDevice.BlendState, GraphicsDevice.RasterizerState) = (depth, blend, cull);
    }

    // The cursor's ray, from the eye. x and y in the window.
    (Vector3 From, Vector3 Way) Ray(float x, float y)
    {
        Matrix4x4.Invert(View.World * View.Projection, out var back);
        var size = GraphicsDevice.Viewport;
        Vector3 At(float z)
        {
            var p = Vector4.Transform(new Vector4(2 * x / size.Width - 1, 1 - 2 * y / size.Height, z, 1), back);
            return new Vector3(p.X, p.Y, p.Z) / p.W;
        }
        var from = At(0);
        return (from, Vector3.Normalize(At(0.9999f) - from));
    }

    public string Pick(float x, float y)  // who is under the cursor, or ""
    {
        var (from, way) = Ray(x, y);
        var (who, near) = ("", 45f);
        foreach (var (id, a) in actors)
        {
            if (!a.IsVisible || Named(id) == "") continue;
            for (int up = 20; up <= 160; up += 20)
            {
                var p = Place(a) + new Vector3(0, up, 0);
                float along = Vector3.Dot(p - from, way), off = Vector3.Distance(from + way * along, p);
                if (along > 0 && off < near) (who, near) = (Named(id), off);
            }
        }
        return who;
    }

    // Where the cursor points on the ground the character stands on, and the facing its line counts along; script axes.
    // --shot's check: a click on each character on screen must pick it (or one drawn over it) and find its place, within a big map's rounding.
    public string CheckMouse()
    {
        var size = GraphicsDevice.Viewport;
        var (right, over, wrong) = (0, new List<string>(), new List<string>());
        foreach (var (id, a) in actors.Where(a => a.Value.IsVisible && Named(a.Key) != ""))
        {
            Vector2? Seen(float up)
            {
                var p = Vector4.Transform(new Vector4(Place(a) + new Vector3(0, up, 0), 1), View.World * View.Projection);
                var at = new Vector2((p.X / p.W + 1) / 2 * size.Width, (1 - p.Y / p.W) / 2 * size.Height);
                return p.W > 0 && at.X >= 0 && at.Y >= 0 && at.X < size.Width && at.Y < size.Height ? at : null;
            }
            if (Seen(80) is { } body) { if (Pick(body.X, body.Y) == Named(id)) ++right; else over.Add($"{Named(id)} gives '{Pick(body.X, body.Y)}'"); }
            if (Seen(0) is { } foot) { float off = Ground(Named(id), foot.X, foot.Y) is { } g ? (g.At - new Vector2(a.Position.X, -a.Position.Z)).Length() : -1; if (off is < 0 or > 10) wrong.Add($"{Named(id)} by {off:0.0}"); }
        }
        return $"mouse: {right} picked{(over.Count > 0 ? ", " + string.Join(", ", over) : "")}{(wrong.Count > 0 ? "; ground WRONG: " + string.Join(", ", wrong) : "; ground ok")}";
    }

    public (Vector2 At, float Along)? Ground(string who, float x, float y)
    {
        int id = actors.Where(a => a.Value.IsVisible && Named(a.Key) == who).Select(a => a.Key).FirstOrDefault(-1);
        if (id < 0) return null;
        var (from, way) = Ray(x, y);
        float n = (actors[id].Position.Y - from.Y) / way.Y;
        if (!float.IsFinite(n) || n <= 0 || n > 20000) return null;
        var p = from + way * n;
        return (new(p.X, -p.Z), Scene.At(id % TwinIds, Frame).Along);
    }

    // The character mirrored, or back, where its body is now; not on screen: about its place.
    public Placing Flip(string who, Placing now)
    {
        int id = actors.Where(a => a.Value.IsVisible && Named(a.Key) == who).Select(a => a.Key).FirstOrDefault(-1);
        return id < 0 ? now with { Mirror = !now.Mirror } : now.Flip(Centre(actors[id].Model.CurrentPose), SpotOf(Scene, Moves, id, Frame));
    }
    public static Vector3 Centre(IEnumerable<Matrix4x4> bones) => bones.Aggregate(Vector3.Zero, (sum, b) => sum + b.Translation) / bones.Count();

    // The model of Roxas on camera now, as the scene's Sora actor it goes with: his body or his close-up; -1: he isn't there.
    public int OnCamera()
    {
        var see = View.World * View.Projection;
        float Seen(ObjectEntity a)
        {
            var place = Matrix4x4.CreateRotationY(a.Rotation.Y) * Matrix4x4.CreateTranslation(Place(a));
            return a.Model.CurrentPose.Count(b => Vector4.Transform(new Vector4((b * place).Translation, 1), see) is var p && p.W > 0 && Math.Abs(p.X) < p.W && Math.Abs(p.Y) < p.W) / (float)a.Model.CurrentPose.Length;
        }
        return actors.Where(a => a.Key >= TwinIds && a.Value.IsVisible && Named(a.Key) == "roxas").OrderByDescending(a => MathF.Round(Seen(a.Value), 1))
            .ThenByDescending(a => Scene.IsCloseUp(Scene.NameOf(a.Key - TwinIds))).Select(a => a.Key - TwinIds).FirstOrDefault(-1);
    }
    public Play Settled(Play p, SceneLines others, int id) => p.Settled(others, Scene, id, spot => poser.Bones(id + TwinIds, actors[id + TwinIds].ObjectName, Scene.AnimationFolder(id), spot));

    // One model alone on nothing, a cell for each pose: a moving picture of the animation list. Not with a scene open.
    readonly Dictionary<string, int> alone = new();  // the models in use -> their actor
    public System.Drawing.Bitmap Sheet(string folder, Matrix4x4[][] poses, int wide, int high, int across)
    {
        if (alone.Count == 0)
        {
            field.RemoveAllActors();
            var room = Get<object>(field, typeof(Kh2Field), "_map");
            foreach (var part in new[] { "_mapMeshGroup", "_skybox0MeshGroup", "_skybox1MeshGroup" }) Get<MeshGroup>(room, typeof(Kh2Map), part).MeshDescriptors = new();
            Get<List<BobEntity>>(room, typeof(Kh2Map), "_bobEntities").Clear();
        }
        if (!alone.TryGetValue(folder, out int id)) Add(id = alone[folder] = alone.Count, Wears(folder, true));
        foreach (var (k, a) in actors) (a.IsVisible, a.Position, a.Rotation) = (k == id, default, default);
        var (model, start, closeUp) = (actors[id].Model, poses[0][0], Scene.IsCloseUp(folder));
        // He stays in the middle, turned as he is from the start of it. Up and down only a jump or a fall is followed.
        float Up(float y) => y - Math.Clamp(y - start.M42, closeUp ? -15 : -45, closeUp ? 15 : 45);
        var turned = poses.Select(p => (Matrix4x4.CreateTranslation(-p[0].M41, -Up(p[0].M42), -p[0].M43) * Matrix4x4.CreateRotationY(0.35f - MathF.Atan2(start.M31, start.M33))) is var turn
            ? p.Select(b => b * turn).ToArray() : null).ToArray();
        var look = new Vector3(0, closeUp ? turned[0].Max(b => b.M42) - 25 : -14, 0);
        field.SetCamera(look + new Vector3(0, 10, closeUp ? 175 : 310), look, 40, 0);
        View.IsEventMode = true;

        int w = across * wide, h = (poses.Length + across - 1) / across * high;
        using var sheet = new RenderTarget2D(GraphicsDevice, w, h, false, SurfaceFormat.Color, DepthFormat.Depth24);
        GraphicsDevice.SetRenderTarget(sheet);
        GraphicsDevice.Clear(Color.CornflowerBlue);
        for (int i = 0; i < turned.Length; ++i)
        {
            GraphicsDevice.Viewport = new(i % across * wide, i / across * high, wide, high);
            model.ApplyMotion(turned[i]);
            state.Draw(new DeltaTimes());
        }
        GraphicsDevice.SetRenderTarget(null);
        var pixels = new Color[w * h];
        sheet.GetData(pixels);
        return Picture(pixels, w, h);
    }
    static System.Drawing.Bitmap Picture(Color[] pixels, int w, int h)
    {
        var full = new System.Drawing.Bitmap(w, h, System.Drawing.Imaging.PixelFormat.Format32bppRgb);
        var bits = full.LockBits(new(0, 0, w, h), System.Drawing.Imaging.ImageLockMode.WriteOnly, full.PixelFormat);
        System.Runtime.InteropServices.Marshal.Copy(pixels.Select(p => p.R << 16 | p.G << 8 | p.B).ToArray(), 0, bits.Scan0, pixels.Length);
        full.UnlockBits(bits);
        return full;
    }

    public string Where(string who)  // for --shot's report
    {
        int id = Scene.Actors.Keys.FirstOrDefault(k => who == "roxas" ? Scene.IsSora(Scene.NameOf(k)) : Scene.NameOf(k) == who, -1);
        if (who == "roxas") id += TwinIds;
        return actors.TryGetValue(id, out var a) && a.IsVisible ? $"{who} {a.ObjectName} at ({a.Position.X:0}, {-a.Position.Y:0}, {-a.Position.Z:0})" : $"{who} not shown";
    }

    public void SavePicture(string file, int wide = 0)  // wide: a JPEG of that width
    {
        int w = GraphicsDevice.PresentationParameters.BackBufferWidth, h = GraphicsDevice.PresentationParameters.BackBufferHeight;
        var pixels = new Color[w * h];
        GraphicsDevice.GetBackBufferData(pixels);
        for (int i = 0; i < pixels.Length; ++i) pixels[i].A = 255;
        if (wide > 0)
        {
            using var full = Picture(pixels, w, h);
            using var small = new System.Drawing.Bitmap(full, wide, h * wide / w);
            small.Save(file, System.Drawing.Imaging.ImageFormat.Jpeg);
            return;
        }
        using var t = new Texture2D(GraphicsDevice, w, h);
        t.SetData(pixels);
        using var f = File.Create(file);
        t.SaveAsPng(f, w, h);
    }
}
