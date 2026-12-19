// Roxas's body on Sora's skeleton (branch roxas-client-model, docs/ROXAS_BRANCH.md), built from this PC's own game
// files with OpenKH's library. Nothing from the game goes into git (build/ is ignored); the friend package ships it.
// Keeps Sora's P_EX100.mdlx (bones, part bones, shadow, collision: RL4), puts in Roxas's P_EX110 mesh groups with
// their headers (RF5) and his texture entry with the crown's slots emptied (RF12), and moves his own weights to each
// bone's twin where the two skeletons match (RF11), else to Sora's nearest weighted bone (RF6); a body bone on Roxas's
// middle whose nearest Sora bone is on one side goes to its first parent Sora has at the same place, or the first
// bone above it that his own mesh rides, instead (RL9, RF21).
// Self-check first: Sora rebuilt from his own mesh through the same code must decode back the same.
// Run from the repo root: dotnet run --project tools/make_roxas [-- <data\kh2> <out dir>]
// Writes <out>/obj/P_EX100.mdlx + Roxas's HD textures in <out>/remastered/obj/P_EX100.mdlx/, <out>_check/ with
// Sora rebuilt and his own HD set (for a no-change bench), and <out>_look/ with the look row (00objentry.bin plus the
// files it names, step 3 below). Exit code 1 if a check fails.
using System.Numerics;
using OpenKh.Kh2;
using OpenKh.Kh2.Models;
using OpenKh.Kh2.Models.VIF;
using OpenKh.Kh2.TextureFooter;

var data = args.Length > 0 ? args[0] : @"D:\SteamLibrary\steamapps\common\KINGDOM HEARTS openkh\data\kh2";
var outDir = args.Length > 1 ? args[1] : Path.Combine("build", "mod_assets", "roxas");
var failures = 0;

// 1. Self-check: Sora through the rebuild path, his own bones (identity map).
var soraBar = ReadBar(Obj("P_EX100.mdlx"));
var check = WriteMdlx(soraBar, Rebind(ReadModel(soraBar), ReadModel(ReadBar(Obj("P_EX100.mdlx"))), i => i), null);
var soraSrc = ReadModel(ReadBar(Obj("P_EX100.mdlx")));
Console.WriteLine($"Sora: {Extras(soraSrc)}");
Verify("Sora rebuilt (self-check)", check, soraSrc, sameWeights: true);
Kept("Sora rebuilt (self-check)", check, Bytes(soraBar, Bar.EntryType.ModelTexture));
if (failures > 0) return 1;
Save(outDir + "_check", check);
CopyHd("P_EX100.mdlx", outDir + "_check");

// 2. Roxas on Sora's skeleton.
// Each Roxas bone goes to its twin (same place in the same tree shape, walked down from the shared part bones: both
// arms, RF11). shortcut: a bone without a twin goes to the nearest weighted Sora bone by rest place; those over 3
// units away (RF6, hair, collar, hip pieces) may bend oddly. Middle stays middle: a body bone on Roxas's middle whose
// nearest Sora bone is on one side (the crotch and seat took Sora's small hanging pieces, RL9, RF18) goes up its
// parents to the first one Sora has (same place, parent at the same place), as Roxas's own rig hangs it, then up
// Sora's parents to the first one his own mesh rides (his bone 3, where the legs hang, carries none: RF21). The head is
// left out: the hair looks right. Bones on one side riding those pieces (18, 33, 224, 226) stay until a look says.
soraBar = ReadBar(Obj("P_EX100.mdlx")); // fresh: the self-check's write replaced its model entry
var sora = ReadModel(soraBar);
var roxBar = ReadBar(Obj("P_EX110.mdlx"));
var rox = ReadModel(roxBar);
var rm = ModelCommon.GetBoneMatrices(rox.Bones);
var sm = ModelCommon.GetBoneMatrices(sora.Bones);
var soraWeighted = Weighted(sora).Order().ToList();
int Skinned(int s) { while (s >= 0 && !soraWeighted.Contains(s)) s = sora.Bones[s].ParentIndex; return s; }
int Nearest(int r) => soraWeighted.MinBy(s => Vector3.Distance(rm[r].Translation, sm[s].Translation));
var twins = Twins(rox, sora, rm, sm);
foreach (var side in new[] { 16, 17 }) // the left and right collar: every bone of both arms has its twin (RF11)
{
    var arm = Under(rox, rox.BoneData.BoneReferences[side]);
    Check(arm.All(twins.ContainsKey), $"arm {side}: {arm.Count(b => !twins.ContainsKey(b))} of {arm.Count} bones without a twin");
}
foreach (var (r, s) in twins) // a twin's parent is the parent's twin
    if (twins.TryGetValue(rox.Bones[r].ParentIndex, out var tp)) Check(sora.Bones[s].ParentIndex == tp, $"twin {r}->{s}: parents differ");
if (failures > 0) return 1;
var map = Weighted(rox).ToDictionary(r => r, r => twins.TryGetValue(r, out var t) ? t : Nearest(r));
var head = Under(rox, rox.BoneData.BoneReferences[0]);
bool Middle(float x) => MathF.Abs(x) < 0.5f;
bool Body(int r) => !twins.ContainsKey(r) && !head.Contains(r) && Middle(rm[r].Translation.X);
var pinned = map.Keys.Where(r => Body(r) && !Middle(sm[map[r]].Translation.X)).Order().ToList();
foreach (var r in pinned)
{
    var a = (int)rox.Bones[r].ParentIndex;
    while (a >= 0 && Same(a) < 0) a = rox.Bones[a].ParentIndex;
    Check(a >= 0, $"bone {r}: no parent Sora has at the same place");
    if (a >= 0) map[r] = Skinned(Same(a));
}
Console.WriteLine($"{pinned.Count} middle bones on a one-sided Sora bone, moved to their first parent Sora has and skins: " +
                  string.Join(", ", pinned.Select(r => $"{r}->{map[r]}")));
foreach (var r in map.Keys.Where(Body)) Check(Middle(sm[map[r]].Translation.X), $"middle bone {r} still on Sora's one-sided bone {map[r]}");
// Roxas's pieces under the pelvis (the Sora bone both thighs hang from) with no twin and all their vertices below the
// hip joints ride the first bone above the pelvis that Sora's own mesh rides, alone, one bone per vertex as his whole
// mesh does (RL9, RF21; your pick 2026-12-19). The waistband pieces above the hip joints (18, 33) keep their map.
int femurL = sora.BoneData.BoneReferences[32], femurR = sora.BoneData.BoneReferences[33];
var pelvis = Enumerable.Range(0, sora.Bones.Count)
    .Single(s => Kids(sora, s).Count(k => Under(sora, k).Contains(femurL) || Under(sora, k).Contains(femurR)) == 2);
var hips = Skinned(pelvis);
int Matched(int r) { var a = (int)rox.Bones[r].ParentIndex; while (a >= 0 && Same(a) < 0) a = rox.Bones[a].ParentIndex; return a < 0 ? -1 : Same(a); }
var roxVerts = rox.Groups.SelectMany(g => g.Mesh.Vertices).ToList();
var family = map.Keys.Where(r => !twins.ContainsKey(r) && Matched(r) == pelvis
    && roxVerts.Where(v => v.BPositions.Any(b => b.BoneIndex == r)).All(v => v.Position.Y < sm[femurL].Translation.Y)).Order().ToArray();
foreach (var r in family) map[r] = hips;
Console.WriteLine($"pieces under the pelvis {pelvis}: {string.Join(", ", family)}, all on {hips}");
foreach (var (r, s) in map) // every weight lands on a bone Sora's own mesh rides (RF21)
    Check(soraWeighted.Contains(s), $"Roxas bone {r} goes to Sora bone {s}, which none of his own vertices ride");
if (failures > 0) return 1;
var moved = map.Where(p => p.Value != Nearest(p.Key)).OrderBy(p => p.Key).ToList();
Console.WriteLine($"{twins.Count} twins; {moved.Count} weighted bones moved from the nearest rule: " +
                  string.Join(", ", moved.Select(p => $"{p.Key}: {Nearest(p.Key)}->{p.Value}")));
var far = map.Where(p => Vector3.Distance(rm[p.Key].Translation, sm[p.Value].Translation) > 3).OrderBy(p => p.Key).ToList();
Console.WriteLine($"{map.Count} Roxas bones -> {map.Values.Distinct().Count()} Sora bones; {far.Count} over 3 units: " +
                  string.Join(", ", far.Select(p => $"{p.Key}->{p.Value}")));
var ties = map.Keys.Where(r => !twins.ContainsKey(r) && !pinned.Contains(r)).Where(r =>
{
    var d = soraWeighted.Select(s => Vector3.Distance(rm[r].Translation, sm[s].Translation)).Order().Take(2).ToArray();
    return d[1] - d[0] < 0.01f;
}).Order().ToList();
Console.WriteLine($"{ties.Count} ties (two Sora bones as near, lowest index taken): " + string.Join(", ", ties.Select(r => $"{r}->{map[r]}")));
var crown = ModelTexture.Read(new MemoryStream(Bytes(soraBar, Bar.EntryType.ModelTexture))).TextureFooterData.TextureAnimationList[2];
Check(crown.BaseSlotIndex == 0x9A && crown.MaximumSlotIndex == 0xA4, "Sora's third face block isn't the crown (F121, F122)");
var roxTexture = NoSlots(Bytes(roxBar, Bar.EntryType.ModelTexture), crown.BaseSlotIndex, crown.MaximumSlotIndex);
if (failures > 0) return 1;
var roxFile = WriteMdlx(soraBar, Rebind(sora, rox, i => map[i]), new MemoryStream(roxTexture));
var roxSrc = ReadModel(ReadBar(Obj("P_EX110.mdlx")));
Console.WriteLine($"Roxas: {Extras(roxSrc)}");
Verify("Roxas on Sora's skeleton", roxFile, roxSrc, sameWeights: false); // rest places and packing only, not the weights
Kept("Roxas on Sora's skeleton", roxFile, roxTexture);
if (failures > 0) return 1;
Save(outDir, roxFile);
CopyHd("P_EX110.mdlx", outDir); // Roxas's textures and face blocks are all kept, so his HD set fits under Sora's name (RL5)

// 3. The look row: Sora's row with its own model name, as his world costumes have (RF25), so the copy can wear Roxas
// while every Sora stays Sora. Its id sits far above the game's highest (other mods add theirs right after it) and
// clear of the ids the lookup swaps for a party member's (RL10). shortcut: a loose whole table, for the bench only;
// shipping needs a mod.yml objentry patch, since a whole table would wipe other mods' rows.
const uint lookId = 0x5A5A, soraId = 0x54;
const string lookName = "P_EX100_RX";
var gameTable = File.ReadAllBytes(Path.Combine(data, "00objentry.bin"));
var rows = Objentry.Read(new MemoryStream(gameTable));
var rowsEnd = 8 + rows.Count * 0x60;
var tail = gameTable[rowsEnd..]; // the game's file pads the table to 16 bytes with 0xCD
byte[] Table(IEnumerable<Objentry> r) { var t = new MemoryStream(); Objentry.Write(t, r); t.Write(tail); return t.ToArray(); }
Check(Table(rows).SequenceEqual(gameTable), "the object table doesn't write back byte for byte");
Check(rows.Count(r => r.ObjectId == soraId) == 1 && rows.All(r => r.ObjectId != lookId) && lookId < 0x10000000
      && (lookId < 0x236 || lookId > 0x3EE) && lookId != 0x62A && lookId != 0x62B, $"object id {lookId:X} taken or swapped by the lookup");
var lookRow = Objentry.Read(new MemoryStream(gameTable)).Single(r => r.ObjectId == soraId); // a fresh copy of Sora's row
lookRow.ObjectId = lookId;
lookRow.ModelName = lookName;
var lookTable = Table(rows.Append(lookRow).OrderBy(r => r.ObjectId));
var at = 8 + rows.Count(r => r.ObjectId < lookId) * 0x60; // where the new row went
var soraRow = gameTable.AsSpan(8 + rows.FindIndex(r => r.ObjectId == soraId) * 0x60, 0x60).ToArray();
var newRow = lookTable.AsSpan(at, 0x60).ToArray();
Check(BitConverter.ToInt32(lookTable, 4) == rows.Count + 1 && lookTable.Length == gameTable.Length + 0x60
      && lookTable.AsSpan(8, at - 8).SequenceEqual(gameTable.AsSpan(8, at - 8))
      && lookTable.AsSpan(at + 0x60).SequenceEqual(gameTable.AsSpan(at)), "the look table changed more than the one row");
Check(Enumerable.Range(0, 0x60).All(i => i < 4 || (i >= 8 && i < 0x28) || newRow[i] == soraRow[i])
      && BitConverter.ToUInt32(newRow, 0) == lookId && System.Text.Encoding.ASCII.GetString(newRow, 8, 0x20).TrimEnd('\0') == lookName,
    "the look row differs from Sora's beyond its id and model name");
var back = Objentry.Read(new MemoryStream(lookTable)).Single(r => r.ObjectId == lookId);
Check(back.AnimationName == "P_EX100.mset" && !back.NoApdx, "the look row doesn't play Sora's motions with its own effects file");
if (failures > 0) return 1;
var lookDir = outDir + "_look";
Directory.CreateDirectory(Path.Combine(lookDir, "obj"));
File.WriteAllBytes(Path.Combine(lookDir, "00objentry.bin"), lookTable);
File.WriteAllBytes(Path.Combine(lookDir, "obj", lookName + ".mdlx"), roxFile);
File.Copy(Obj("P_EX100.a.us"), Path.Combine(lookDir, "obj", lookName + ".a.us"), true); // a row's .a.us goes by its model (RF25)
Console.WriteLine($"look row {lookId:X} ({lookName}, Sora's motions) in a table of {rows.Count + 1} rows; wrote {lookDir}");
CopyHd("P_EX110.mdlx", lookDir, lookName + ".mdlx");
CopyHd("P_EX100.a.us", lookDir, lookName + ".a.us");
return 0;

string Obj(string name) => Path.Combine(data, "obj", name);
Bar ReadBar(string path) => Bar.Read(new MemoryStream(File.ReadAllBytes(path)));
Bar.Entry Entry(Bar bar, Bar.EntryType type) => bar.First(e => e.Type == type);
ModelSkeletal ReadModel(Bar bar) => ModelSkeletal.Read(Entry(bar, Bar.EntryType.Model).Stream);
HashSet<int> Weighted(ModelSkeletal m) =>
    m.Groups.SelectMany(g => g.Mesh.Vertices).SelectMany(v => v.BPositions).Select(b => b.BoneIndex).ToHashSet();

// Roxas bone -> Sora bone at the same rest place, walked down both trees in step from each shared part bone; below a
// bone whose children differ in number, or a child whose subtree size differs, nothing is paired.
Dictionary<int, int> Twins(ModelSkeletal r, ModelSkeletal s, Matrix4x4[] rMat, Matrix4x4[] sMat)
{
    var twins = new Dictionary<int, int>();
    void Walk(int a, int b)
    {
        if (Vector3.Distance(rMat[a].Translation, sMat[b].Translation) > 0.01f) return;
        if (twins.TryGetValue(a, out var had)) { Check(had == b, $"bone {a} has two twins, {had} and {b}"); return; }
        twins[a] = b;
        var (ka, kb) = (Kids(r, a), Kids(s, b));
        if (ka.Count != kb.Count) return;
        for (var i = 0; i < ka.Count; i++)
            if (Under(r, ka[i]).Count == Under(s, kb[i]).Count) Walk(ka[i], kb[i]);
    }
    for (var k = 0; k < r.BoneData.BoneReferences.Length; k++)
        if (r.BoneData.BoneReferences[k] >= 0 && s.BoneData.BoneReferences[k] >= 0)
            Walk(r.BoneData.BoneReferences[k], s.BoneData.BoneReferences[k]);
    return twins;
}

// Roxas bone a's twin, or the one Sora bone at its place whose parent sits where a's parent does; -1 if none.
int Same(int a)
{
    if (twins.TryGetValue(a, out var t)) return t;
    bool At(int x, int y) => x < 0 || y < 0 ? x == y : Vector3.Distance(rm[x].Translation, sm[y].Translation) < 0.01f;
    var found = Enumerable.Range(0, sora.Bones.Count).Where(s => At(a, s) && At(rox.Bones[a].ParentIndex, sora.Bones[s].ParentIndex)).ToList();
    return found.Count == 1 ? found[0] : -1;
}

List<int> Kids(ModelSkeletal m, int b) => Enumerable.Range(0, m.Bones.Count).Where(i => m.Bones[i].ParentIndex == b).ToList();
HashSet<int> Under(ModelSkeletal m, int top) => Kids(m, top).SelectMany(k => Under(m, k)).Append(top).ToHashSet();

// The texture entry with the face blocks' slot table entries for slots lo..hi emptied (byte patch, nothing else moves).
// Each TEXA tag: +0x10 base slot, +0x12 max slot, +0x20 slot table offset from tag+8, u16 entries (raw-texture.md).
byte[] NoSlots(byte[] tex, int lo, int hi)
{
    var blocks = ModelTexture.Read(new MemoryStream(tex)).TextureFooterData.TextureAnimationList;
    var tags = Enumerable.Range(0, tex.Length - 0x30).Where(o => tex[o] == 'T' && tex[o + 1] == 'E' && tex[o + 2] == 'X' && tex[o + 3] == 'A'
        && blocks.Any(a => BitConverter.ToUInt16(tex, o + 10) == a.TextureIndex && BitConverter.ToUInt16(tex, o + 0x10) == a.BaseSlotIndex
                           && BitConverter.ToUInt16(tex, o + 0x12) == a.MaximumSlotIndex)).ToList();
    Check(tags.Count == blocks.Count, $"{tags.Count} face block tags found, want {blocks.Count}");
    var output = (byte[])tex.Clone();
    var emptied = new List<string>();
    foreach (var o in tags)
    {
        int lowest = BitConverter.ToUInt16(tex, o + 0x10), highest = BitConverter.ToUInt16(tex, o + 0x12);
        var table = o + 8 + BitConverter.ToInt32(tex, o + 0x20);
        for (var slot = Math.Max(lo, lowest); slot <= Math.Min(hi, highest); slot++)
        {
            var at = table + 2 * (slot - lowest);
            if (BitConverter.ToUInt16(output, at) == 0) continue;
            emptied.Add($"block {tags.IndexOf(o)} slot {slot}: animation {BitConverter.ToUInt16(output, at) - 1}");
            output[at] = output[at + 1] = 0;
        }
    }
    var after = ModelTexture.Read(new MemoryStream(output)).TextureFooterData.TextureAnimationList; // only those entries changed
    for (var i = 0; i < blocks.Count; i++)
        for (var j = 0; j < blocks[i].SlotTable.Length; j++)
        {
            var slot = blocks[i].BaseSlotIndex + j;
            Check(after[i].SlotTable[j] == (slot >= lo && slot <= hi ? 0 : blocks[i].SlotTable[j]), $"block {i} slot {slot}: wrong after the patch");
        }
    Check(tex.Zip(output).Count(p => p.First != p.Second) <= 2 * emptied.Count, "the patch changed more than the slot entries");
    Console.WriteLine($"crown slots {lo}-{hi} emptied on Roxas's face: " + (emptied.Count > 0 ? string.Join(", ", emptied) : "none were set"));
    return output;
}

// A mesh vertex at its rest place, weighted to Sora's bones (weights merged where two bones map to one).
VifCommon.VifVertex Corner(ModelCommon.UVBVertex v, Matrix4x4[] bones, Func<int, int> toSora)
{
    var c = new VifCommon.VifVertex
    {
        AbsolutePosition = v.Position, UvCoord = new VifCommon.UVCoord((short)v.U, (short)v.V), Color = v.Color, Normal = v.Normal
    };
    foreach (var w in v.BPositions.GroupBy(b => toSora(b.BoneIndex), b => b.Position.W))
        c.RelativePositions.Add(new VifCommon.BoneRelativePosition
        {
            BoneIndex = w.Key, Weight = w.Sum(), Coord = ModelCommon.getRelativePosition(v.Position, bones[w.Key], w.Sum())
        });
    return c;
}

List<DmaVifPacket> Pack(VifMesh mesh)
{
    // OpenKH issue #1300: the packer can throw on many multi-weight vertices; a lower MEMORY_LIMIT avoids it.
    for (var limit = 0xE0; ; limit -= 0x10)
    {
        VifProcessor.MEMORY_LIMIT = limit;
        try { return VifProcessor.vifMeshToDmaVifPackets(mesh); }
        catch (Exception e) when (limit > 0x40 && e.Message.Contains("size exceeded"))
        {
            Console.WriteLine($"  packer retry below 0x{limit:X}");
        }
    }
}

// Sora's model with src's mesh groups, as OpenKH's importer builds one (MdlxEditorImporter.replaceMeshModelSkeletal).
ModelSkeletal Rebind(ModelSkeletal soraModel, ModelSkeletal src, Func<int, int> toSora)
{
    var bones = ModelCommon.GetBoneMatrices(soraModel.Bones);
    var model = new ModelSkeletal
    {
        ModelHeader = soraModel.ModelHeader, TextureCount = src.TextureCount, Bones = soraModel.Bones,
        BoneData = soraModel.BoneData, Shadow = soraModel.Shadow, Groups = new()
    };
    var address = VifUtils.calcBaseAddress(soraModel.Bones.Count, src.Groups.Count);
    VifProcessor.LoadOptions(src.Groups.Select(g =>
    {
        bool colors = g.Mesh.Vertices.All(v => v.Color != null), normals = g.Mesh.Vertices.All(v => v.Normal != null);
        return new VifProcessor.MeshOptions(colors, colors, normals, normals);
    }).ToList());
    foreach (var g in src.Groups)
    {
        var mesh = new VifMesh();
        foreach (var t in g.Mesh.Triangles) // one vertex object per corner: VifFace writes its draw flag into the vertex
            mesh.Faces.Add(new VifCommon.VifFace(Corner(g.Mesh.Vertices[t[0]], bones, toSora),
                Corner(g.Mesh.Vertices[t[1]], bones, toSora), Corner(g.Mesh.Vertices[t[2]], bones, toSora)));
        var group = VifProcessor.getSkeletalGroup(Pack(mesh), 0, address);
        group.Header.AttributesBitfield = g.Header.AttributesBitfield; // the packer leaves these zero (RL2)
        group.Header.TextureIndex = g.Header.TextureIndex;
        group.Header.Alternative = g.Header.Alternative;
        model.Groups.Add(group);
        address += VifProcessor.getGroupSize(group);
        VifProcessor.NextMeshOptions();
    }
    return model;
}

// Sora's file with the new model entry (and texture entry, if given); his collision stays.
byte[] WriteMdlx(Bar bar, ModelSkeletal model, Stream texture)
{
    var modelEntry = Entry(bar, Bar.EntryType.Model);
    var head = new byte[0x90]; // the reserved bytes before the model header, kept as they were
    modelEntry.Stream.Position = 0;
    modelEntry.Stream.ReadExactly(head);
    var ms = new MemoryStream();
    ms.Write(head);
    model.Write(ms);
    modelEntry.Stream = ms;
    if (texture != null) Entry(bar, Bar.EntryType.ModelTexture).Stream = texture;
    foreach (var e in bar) e.Stream.Position = 0;
    var file = new MemoryStream();
    Bar.Write(file, bar);
    return file.ToArray();
}

// Reads the written file back and compares every triangle's corners with the source's: rest place, UVs, and (for the
// self-check) the weights. Every vertex must weigh 1 in all and point at a real bone.
void Verify(string name, byte[] file, ModelSkeletal src, bool sameWeights)
{
    var back = ReadModel(Bar.Read(new MemoryStream(file)));
    Check(back.Groups.Count == src.Groups.Count, $"{name}: {back.Groups.Count} groups, want {src.Groups.Count}");
    for (var gi = 0; gi < Math.Min(back.Groups.Count, src.Groups.Count); gi++)
    {
        var a = src.Groups[gi];
        var b = back.Groups[gi];
        Check(a.Header.AttributesBitfield == b.Header.AttributesBitfield && a.Header.TextureIndex == b.Header.TextureIndex,
            $"{name} group {gi}: header bits");
        Check(a.Mesh.Triangles.Count == b.Mesh.Triangles.Count,
            $"{name} group {gi}: {b.Mesh.Triangles.Count} triangles, want {a.Mesh.Triangles.Count}");
        for (var k = 0; k < Math.Min(a.Mesh.Triangles.Count, b.Mesh.Triangles.Count); k++)
        {
            var (ta, tb) = (a.Mesh.Triangles[k], b.Mesh.Triangles[k]); // same corners in the same turning order (winding)
            Check(Enumerable.Range(0, 3).Any(r => Enumerable.Range(0, 3).All(j =>
                    SameCorner(a.Mesh.Vertices[ta[j]], b.Mesh.Vertices[tb[(j + r) % 3]], sameWeights))),
                $"{name} group {gi} triangle {k}: corners or winding differ");
        }
        foreach (var v in b.Mesh.Vertices)
            Check(v.BPositions.All(p => p.BoneIndex >= 0 && p.BoneIndex < back.Bones.Count)
                  && MathF.Abs(v.BPositions.Sum(p => p.Position.W) - 1) < 0.01f, $"{name} group {gi}: a vertex's weights are off");
    }
    Console.WriteLine($"{name}: {back.Groups.Count} groups, {back.Groups.Sum(g => g.Mesh.Triangles.Count)} triangles, " +
                      $"{file.Length} bytes, {(failures == 0 ? "PASS" : "FAIL")}");
}

bool SameCorner(ModelCommon.UVBVertex x, ModelCommon.UVBVertex y, bool weights) =>
    Vector3.Distance(x.Position, y.Position) < 0.01f && x.U == y.U && x.V == y.V && (!weights || SameWeights(x, y));

bool SameWeights(ModelCommon.UVBVertex x, ModelCommon.UVBVertex y) => x.BPositions.Count == y.BPositions.Count &&
    x.BPositions.All(p => y.BPositions.Any(q => q.BoneIndex == p.BoneIndex && MathF.Abs(q.Position.W - p.Position.W) < 0.001f));

// What the build keeps from the game's files must come out byte for byte: the reserved head, bone data, bones, shadow
// and collision from Sora's file, and the texture entry as built (its source's, crown slots emptied for Roxas).
void Kept(string name, byte[] file, byte[] texture)
{
    var (back, game) = (Bar.Read(new MemoryStream(file)), ReadBar(Obj("P_EX100.mdlx")));
    Check(Bytes(back, Bar.EntryType.ModelCollision).SequenceEqual(Bytes(game, Bar.EntryType.ModelCollision)), $"{name}: collision changed");
    Check(Bytes(back, Bar.EntryType.ModelTexture).SequenceEqual(texture), $"{name}: texture entry changed");
    var (m1, m2) = (Bytes(game, Bar.EntryType.Model), Bytes(back, Bar.EntryType.Model));
    var (h1, h2) = (ReadModel(game), ReadModel(back));
    Check(m1.AsSpan(0, 0x90).SequenceEqual(m2.AsSpan(0, 0x90)), $"{name}: reserved head changed");
    Check(m1.AsSpan(0x90 + (int)h1.BoneDataOffset, 0x120).SequenceEqual(m2.AsSpan(0x90 + (int)h2.BoneDataOffset, 0x120)),
        $"{name}: bone data (part bones) changed");
    Check(m1.AsSpan(0x90 + (int)h1.BoneOffset, h1.BoneCount * 64).SequenceEqual(m2.AsSpan(0x90 + (int)h2.BoneOffset, h2.BoneCount * 64)),
        $"{name}: bones changed");
    // the game's model entry ends in 16 zero bytes after the shadow; OpenKH's writer doesn't add them
    var s1 = m1.AsSpan(0x90 + (int)h1.ModelHeader.Size);
    var s2 = m2.AsSpan(0x90 + (int)h2.ModelHeader.Size);
    Check(s2.Length <= s1.Length && s1[..s2.Length].SequenceEqual(s2) && !s1[s2.Length..].ContainsAnyExcept((byte)0),
        $"{name}: shadow changed");
    Console.WriteLine($"{name}: kept parts {(failures == 0 ? "PASS" : "FAIL")}");
}

byte[] Bytes(Bar bar, Bar.EntryType type)
{
    var s = Entry(bar, type).Stream;
    var b = new byte[s.Length];
    s.Position = 0;
    s.ReadExactly(b);
    return b;
}

string Extras(ModelSkeletal m) => $"{m.Groups.Count(g => g.Mesh.Vertices.Any(v => v.Color != null))} groups with vertex colours, " +
                                   $"{m.Groups.Count(g => g.Mesh.Vertices.Any(v => v.Normal != null))} with normals";

void CopyHd(string modelName, string dir, string asName = "P_EX100.mdlx")
{
    var hdOut = Path.Combine(dir, "remastered", "obj", asName);
    Directory.CreateDirectory(hdOut);
    foreach (var f in Directory.GetFiles(hdOut, "*.dds")) File.Delete(f);
    foreach (var f in Directory.GetFiles(Path.Combine(data, "remastered", "obj", modelName), "*.dds"))
        File.Copy(f, Path.Combine(hdOut, Path.GetFileName(f)));
    Console.WriteLine($"copied {Directory.GetFiles(hdOut).Length} HD textures ({modelName}) to {hdOut}");
}

void Check(bool ok, string what)
{
    if (!ok && failures++ < 20) Console.WriteLine("FAIL: " + what);
}

void Save(string dir, byte[] file)
{
    var path = Path.Combine(dir, "obj", "P_EX100.mdlx");
    Directory.CreateDirectory(Path.GetDirectoryName(path)!);
    File.WriteAllBytes(path, file);
    Console.WriteLine("wrote " + path);
}
