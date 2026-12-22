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
using OpenKh.Kh2Anim.Mset;
using OpenKh.Kh2Anim.Mset.Interfaces;
using Color = Microsoft.Xna.Framework.Color;
using MeshGroup = OpenKh.Engine.MonoGame.MeshGroup;
using Vector2 = System.Numerics.Vector2;
using Vector3 = System.Numerics.Vector3;

namespace SceneEditor;

// OpenKH's game window, showing one scene at one frame. Its engine loads and draws; where everyone stands, their poses
// and what is hidden come from here. (Its own EventPlayer skips frame 0, heights, holds and parts, and doesn't solve legs.)
public class Stage : OpenKhGame
{
    const BindingFlags Hidden = BindingFlags.NonPublic | BindingFlags.Instance;
    const int TwinIds = 1000;  // the twin of actor n is n + 1000 here

    class Clip { public string Motion; public IAnimMatricesProvider Pose; public double At; }
    readonly Dictionary<int, Clip> clips = new();
    readonly Dictionary<int, int[]> parts = new();  // per mesh of an actor: its part number
    readonly Dictionary<string, byte[]> models = new();
    MapState state;
    Kh2Field field;
    Kernel kernel;
    Dictionary<int, ObjectEntity> actors;
    List<MeshDescriptor> map;
    List<(int Group, HashSet<int> Meshes)> groups;
    string room;

    public Scene Scene;
    public int Frame;
    public Dictionary<string, Placing> Moves = new();
    public bool FreeCamera;
    Vector3 eye;
    float yaw, pitch;
    public Action BeforeFrame = () => { };        // before each frame
    public Action<Stage> Drawn = _ => { };  // after each frame

    static T Get<T>(object o, Type t, string field) => (T)t.GetField(field, Hidden).GetValue(o);

    static OpenKhGameStartup Startup(string openkh)
    {
        var o = new OpenKhGameStartup();
        void Set(string name, object value) => typeof(OpenKhGameStartup).GetProperty(name).GetSetMethod(true).Invoke(o, new[] { value });
        Set("ContentPath", Path.Combine(openkh, "data", "kh2"));
        Set("ModPath", Path.Combine(openkh, "mod", "kh2"));  // the last Build: Roxas's models and rows
        Set("InitialState", 1);
        Set("InitialMap", 2);
        Set("InitialPlace", 25);
        return o;
    }

    public Stage(string openkh) : base(Startup(openkh)) => Content.RootDirectory = Path.Combine(openkh, "Apps", "Content");

    protected override void Initialize()
    {
        base.Initialize();
        Window.Title = "Cutscene stage";
        state = Get<MapState>(this, typeof(OpenKhGame), "state");
        field = (Kh2Field)state.Field;
        kernel = state.Kernel;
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
        clips.Clear();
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
        using var s = Open($"obj/{a.ObjectName}.mdlx");
        var mdlx = Bar.Read(s).First(e => e.Type == Bar.EntryType.Model).Stream;
        // A chain's part number: bits 6-10 of its attributes (OpenKH ModelSkeletal); a mesh per DmaVif, in order.
        parts[id] = Mdlx.Read(mdlx).SubModels.First().DmaChains.SelectMany(c => c.DmaVifs.Select(_ => (c.RenderFlags >> 6) & 31)).ToArray();
    }

    MemoryStream Open(string file)
    {
        if (!models.TryGetValue(file, out var bytes))
        {
            using var s = kernel.DataContent.FileOpen(file);
            models[file] = bytes = s.ReadAllBytes();
        }
        return new MemoryStream(bytes);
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

    // Who a line's name means, as in the DLL: the twin, the scene's own Sora, or the model. A held Keyblade goes with its hand.
    Placing MoveFor(int id, bool held)
    {
        bool twin = id >= TwinIds;
        var model = Scene.NameOf(twin ? id - TwinIds : id);
        if (held && Scene.IsKeyblade(model)) return Placing.None;
        if (twin) return Moves.GetValueOrDefault("roxas", Placing.Automatic);
        return Moves.GetValueOrDefault(Scene.IsSora(model) || Scene.IsKeyblade(model) ? "sora" : model, Placing.None);
    }

    void Pose()
    {
        foreach (var (id, a) in actors)
        {
            var spot = Scene.At(id % TwinIds, Frame);
            a.IsVisible = spot.Shown && a.Model != null;
            if (!a.IsVisible) continue;
            var (at, facing) = MoveFor(id, spot.Holder >= 0).Place(spot.At, spot.Facing);
            a.Position = new(at.X, -at.Y, -at.Z);  // the script's axes, turned half around x
            a.Rotation = new(0, (180 - facing) * MathF.PI / 180, 0);  // checked against the game, tt_event_802
            a.Model.ApplyMotion(Bones(id, a, spot) ?? a.Model.InitialPose);
            if (spot.Parts != null)
            {
                var shown = spot.Parts.Select(p => (int)p).ToHashSet();  // SeqPart lists the parts shown (L72)
                for (int i = 0; i < a.Model.MeshDescriptors.Count; ++i)
                    if (!shown.Contains(parts[id][i])) a.Model.MeshDescriptors[i] = Nothing;
            }
        }
        foreach (var (id, a) in actors)  // after everyone's pose: what a hand holds
        {
            var spot = Scene.At(id % TwinIds, Frame);
            if (!a.IsVisible || spot.Holder < 0) continue;
            int with = id >= TwinIds && actors.ContainsKey(spot.Holder + TwinIds) ? spot.Holder + TwinIds : spot.Holder;
            if (!actors.TryGetValue(with, out var holder) || !holder.IsVisible || spot.Bone >= holder.Model.CurrentPose.Length) { a.IsVisible = false; continue; }
            var hand = holder.Model.CurrentPose[spot.Bone];
            a.Model.ApplyMotion(a.Model.CurrentPose.Select(b => b * hand).ToArray());
            (a.Position, a.Rotation) = (holder.Position, holder.Rotation);
        }
        var hidden = groups.Where(g => Scene.MapGroup(g.Group, Frame) == false).SelectMany(g => g.Meshes).ToHashSet();
        var drawn = Get<MeshGroup>(Get<object>(field, typeof(Kh2Field), "_map"), typeof(Kh2Map), "_mapMeshGroup");
        drawn.MeshDescriptors = hidden.Count == 0 ? map : map.Where((_, i) => !hidden.Contains(i)).ToList();
    }
    static readonly MeshDescriptor Nothing = new() { Vertices = Array.Empty<PositionColoredTextured>(), Indices = Array.Empty<int>() };

    // The PS2 game's own animation code (OpenKh.Kh2AnimEmu): solves the legs too.
    System.Numerics.Matrix4x4[] Bones(int id, ObjectEntity a, Spot spot)
    {
        if (!clips.TryGetValue(id, out var clip) || clip.Motion != spot.Motion)
        {
            clips[id] = clip = new Clip { Motion = spot.Motion };
            var w = spot.Motion.Split("anm_")[^1].Split('/');  // as OpenKH's EventPlayer.GetAnmPath
            var file = w.Length < 2 ? "" : $"{w[0]}/{Scene.AnimationFolder(id % TwinIds)}/{w[1]}.anb";
            file = new[] { "anm/fm/", "anm/us/" }.Select(p => p + file).FirstOrDefault(kernel.DataContent.FileExists);
            if (file == null) { Console.WriteLine($"no animation: {spot.Motion} for {Scene.AnimationFolder(id % TwinIds)}"); return null; }
            try { clip.Pose = new AnbIndir(Bar.Read(Open(file))).GetAnimProvider(Open($"obj/{a.ObjectName}.mdlx")); }
            catch (Exception e) { Console.WriteLine($"animation {file} on {a.ObjectName}: {e.Message}"); return null; }
        }
        if (clip.Pose == null) return null;
        double t = spot.MotionFrame, end = clip.Pose.FrameEnd, loop = clip.Pose.FrameLoop;
        if (t > end) t = spot.Loops && end > loop ? loop + (t - loop) % (end - loop) : end;
        var bones = clip.Pose.ProvideMatrices(t - clip.At);
        clip.At = t;
        return bones;
    }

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
        Get<OpenKh.Engine.Camera>(state, typeof(MapState), "_camera").IsEventMode = true;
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
        Look();
    }

    protected override void Draw(GameTime time)
    {
        if (Scene == null) { GraphicsDevice.Clear(Color.Black); return; }
        base.Draw(time);
        Drawn(this);
    }

    public string Where(string who)  // for --shot's report
    {
        int id = Scene.Actors.Keys.FirstOrDefault(k => who == "roxas" ? Scene.IsSora(Scene.NameOf(k)) : Scene.NameOf(k) == who, -1);
        if (who == "roxas") id += TwinIds;
        return actors.TryGetValue(id, out var a) && a.IsVisible ? $"{who} {a.ObjectName} at ({a.Position.X:0}, {-a.Position.Y:0}, {-a.Position.Z:0})" : $"{who} not shown";
    }

    public void SavePicture(string file)
    {
        int w = GraphicsDevice.PresentationParameters.BackBufferWidth, h = GraphicsDevice.PresentationParameters.BackBufferHeight;
        var pixels = new Color[w * h];
        GraphicsDevice.GetBackBufferData(pixels);
        for (int i = 0; i < pixels.Length; ++i) pixels[i].A = 255;
        using var t = new Texture2D(GraphicsDevice, w, h);
        t.SetData(pixels);
        using var f = File.Create(file);
        t.SaveAsPng(f, w, h);
    }
}
