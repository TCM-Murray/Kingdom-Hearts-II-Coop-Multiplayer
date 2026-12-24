// Sora's and his Keyblade's motion sets with the Mickey-rescue motions added (downed state, src/dll/downed.cpp).
// Motions 252 (lying on the ground with stars), 253 (getting up) and 254 (getting up with half HP, after Mickey's last-HP
// Potion) exist only in Mickey's P_EX200.mset, as type-20 entries: small archives with per-character sub-motions. Group
// "0010" holds Sora's (228 bones, like every Sora motion), "0011" the Keyblade's (12 bones: it reappears in his hand). Here
// they become plain entries at the same slots (motion id * 4), so the game's normal SetMotion finds them on Sora; the
// Keyblade's part goes into W_EX010.mset, which has the same 839 slots.
using System.Text;

static class Msets
{
    const int TypeAnb = 17, Slots = 839;

    // file -> bones, motion id -> (entry in Mickey's set, sub-motion inside it), verified 2026-10-06 by bone count
    static readonly (string File, int Bones, (int Motion, int Entry, int Sub)[] Wanted)[] Targets =
    [
        ("P_EX100.mset", 0xE4, [(252, 1008, 2), (253, 1012, 1), (254, 1016, 1)]),
        ("W_EX010.mset", 12, [(253, 1012, 5), (254, 1016, 5)]),
    ];

    record struct Entry(ushort Type, ushort Dup, uint Name, int Offset, int Size);

    static List<Entry> Entries(byte[] d)
    {
        if (BitConverter.ToUInt32(d, 0) != 0x01524142) throw new InvalidDataException("not a BAR");
        return Enumerable.Range(0, BitConverter.ToInt32(d, 4)).Select(i => 0x10 + i * 16).Select(o => new Entry(
            BitConverter.ToUInt16(d, o), BitConverter.ToUInt16(d, o + 2), BitConverter.ToUInt32(d, o + 4),
            BitConverter.ToInt32(d, o + 8), BitConverter.ToInt32(d, o + 12))).ToList();
    }

    static byte[] Part(byte[] d, Entry e) => d[e.Offset..(e.Offset + e.Size)];

    static int Bones(byte[] anb)
    {
        var motion = Entries(anb).FirstOrDefault(e => e.Type == 9 && e.Size >= 0xA2);
        return motion.Size == 0 ? 0 : BitConverter.ToUInt16(anb, motion.Offset + 0xA0);
    }

    public static void Make(string data, string outDir)
    {
        var mickey = File.ReadAllBytes(Path.Combine(data, "obj", "P_EX200.mset"));
        foreach (var t in Targets)
            File.WriteAllBytes(Path.Combine(outDir, t.File), Build(File.ReadAllBytes(Path.Combine(data, "obj", t.File)), t.File, t.Bones, t.Wanted, mickey));
    }

    static byte[] Build(byte[] sora, string file, int bones, (int Motion, int Entry, int Sub)[] wanted, byte[] mickey)
    {
        var old = Entries(sora);
        if (old.Count != Slots) throw new InvalidDataException($"{file} has {old.Count} entries, not {Slots}: a game update, or changed by another mod?");
        var added = new SortedDictionary<int, (uint Name, byte[] Anb)>();
        foreach (var (motion, entry, sub) in wanted)
        {
            var group = Entries(mickey)[entry];
            if (group.Type != 20) throw new InvalidDataException($"Mickey's entry {entry} is of type {group.Type}");
            var inner = Part(mickey, group);
            var e = Entries(inner)[sub];
            var anb = Part(inner, e);
            if (e.Type != TypeAnb || Bones(anb) != bones) throw new InvalidDataException($"{file} motion {motion}: wrong skeleton");
            added[motion * 4] = (e.Name, anb);
        }
        int count = added.Keys.Max() + 1, tableEnd = 0x10 + 16 * count, oldEnd = 0x10 + 16 * old.Count, shift = tableEnd - oldEnd;
        var dummy = BitConverter.ToUInt32(Encoding.ASCII.GetBytes("DUMM"));
        var table = old.Select(e => e with { Offset = e.Offset + shift }).ToList();
        var dummyAt = table.First(e => e.Name == dummy).Offset;
        var body = new MemoryStream();
        body.Write(sora, oldEnd, sora.Length - oldEnd);
        for (var slot = old.Count; slot < count; ++slot)
        {
            if (!added.TryGetValue(slot, out var m)) { table.Add(new Entry(TypeAnb, 1, dummy, dummyAt, 0)); continue; }
            while (body.Length % 16 != 0) body.WriteByte(0);
            table.Add(new Entry(TypeAnb, 0, m.Name, tableEnd + (int)body.Length, m.Anb.Length));
            body.Write(m.Anb);
        }
        var result = new MemoryStream();
        var w = new BinaryWriter(result);
        w.Write(sora, 0, 4);
        w.Write(count);
        w.Write(sora, 8, 8);
        foreach (var e in table) { w.Write(e.Type); w.Write(e.Dup); w.Write(e.Name); w.Write(e.Offset); w.Write(e.Size); }
        w.Write(body.ToArray());
        var made = result.ToArray();
        // Round trip: the old motions are byte-identical, the new ones resolve to motions of this skeleton.
        var check = Entries(made);
        for (var i = 0; i < old.Count; ++i)
            if (!Part(made, check[i]).AsSpan().SequenceEqual(Part(sora, old[i]))) throw new InvalidDataException($"{file}: entry {i} changed");
        if (added.Keys.Any(s => Bones(Part(made, check[s])) != bones)) throw new InvalidDataException($"{file}: a new motion can't be read back");
        Console.WriteLine($"{file}: {count} entries, {made.Length} bytes (was {sora.Length})");
        return made;
    }
}
