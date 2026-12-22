using System.Numerics;
using System.Reflection;
using OpenKh.Common;
using OpenKh.Kh2;
using OpenKh.Kh2Anim.Mset;
using OpenKh.Kh2Anim.Mset.EmuRunner;

namespace SceneEditor;

// One motion on one model, solved by the PS2 game's own code in OpenKH's emulator (32 MB each). OpenKH has that code only as
// far as the animations it was recorded with ran it; the pieces others need are added here (Fill).
public class Ps2Motion
{
    readonly Mlink link = new();
    readonly AnimReader head;
    // In scene frames (30 a second) from the motion's first one. AnimReader's names mislead: FrameLoop is that first frame,
    // FrameCount the frame it returns to (OpenKH's motion.md has them right).
    public float End => (head.FrameEnd - head.FrameLoop) * 30 / head.FramePerSecond;
    public float Return => (head.FrameCount - head.FrameLoop) * 30 / head.FramePerSecond;

    public Ps2Motion(Stream animation, Stream model)
    {
        var motion = Bar.Read(animation).First(e => e.Type == Bar.EntryType.Motion).Stream;
        head = new(motion);
        Fill();
        model.Position = motion.Position = 0;
        Solve(0, model, motion);  // loads both, and puts the recorded pieces back over ours
        Fill();
    }

    // The PS2 code counts 60ths of a second, as the game's own clock does.
    public Matrix4x4[] At(double frame) => Solve(head.FrameLoop * 60 / head.FramePerSecond + frame * 2, null, null);

    Matrix4x4[] Solve(double tick, Stream model, Stream motion)
    {
        var result = new MemoryStream();
        link.Permit(model, head.cntb1, motion, head.cntb2, 0, (float)tick, result);
        result.Position = 0;
        return Enumerable.Range(0, head.cntb1).Select(_ => result.ReadMatrix4x4()).ToArray();
    }

    // The missing pieces, by their PS2 address: read from the PC game's pose code (exe+0x1D3B80) and, where the PS2 code has
    // the same branch twice, from the recorded one. s2 is the bone; s0 the motion's tables, s5 the model's.
    void Fill()
    {
        static object Field(object o, string name) => o.GetType().GetField(name, BindingFlags.NonPublic | BindingFlags.Instance).GetValue(o);
        var ee = (CustEE)Field(link, "ee");
        var code = (SortedDictionary<uint, MobUt.Tx8>)Field(Field(link, "o1"), "dicti2a");
        void Piece(uint at, uint next, Action work) => code[at] = () => { ee.pc = next; work(); };
        uint Read(uint at) => ee.eeRead32(at);
        uint Bones() => ee.eeRead16(Read(ee.s0.UL0 + 4) + 0x10);
        // The bone's row in one of the model's tables; a helper bone (IK) comes after the model's and has its row in the motion.
        uint Row(uint table, uint size, uint helpers) =>
            ee.s2.UL0 < Bones() ? Read(ee.s5.UL0 + table) + ee.s2.UL0 * size : helpers + (ee.s2.UL0 - Bones()) * 64;
        uint Helpers() => Read(ee.s0.UL0 + 4) + Read(Read(ee.s0.UL0 + 4) + 0x18);
        void World(uint bone)  // the matrix of one of the model's bones: table, offset
        {
            ee.t6.SD0 = (int)Read(ee.s5.UL0 + 0x2C);
            ee.t7.SD0 = (int)(bone * 64);
        }
        float Number(uint at) => BitConverter.UInt32BitsToSingle(Read(at));

        // A bone that takes another's size and has no parent: as it is (with a parent: divided by the parent's).
        Piece(0x12D27C, 0x129DF8, () =>
        {
            uint from = Read(ee.s0.UL0 + 0x14) + ee.s2.UL0 * 16, to = Row(0x1C, 16, Helpers() + 0x10);
            for (uint i = 0; i < 16; i += 4) ee.eeWrite32(to + i, Read(from + i));
            ee.t7.SD0 = 0x200000;  // the flag looked at next
        });
        // A limb of two bones: of the constraints on its turn only kind 4, where the knee or elbow points, counts.
        Piece(0x12AA0C, 0x12AA1C, () => { if (ee.eeRead8(Read(ee.sp.UL0 + 0x218)) != 4) ee.eeWrite32(ee.sp.UL0 + 0x218, 0); });
        // Such a point, seen from the limb's parent (sp + 0x40: that one's matrix, turned round), handed to the solver below.
        Piece(0x12AF8C, 0x12B7A8, () =>
        {
            uint bone = ee.eeRead16(Read(ee.sp.UL0 + 0x218) + 4), back = ee.sp.UL0 + 0x40;
            uint at = (bone < Bones() ? Read(ee.s5.UL0 + 0x2C) + bone * 64 : Read(ee.s0.UL0 + 0x10) + (bone - Bones()) * 64) + 0x30;
            for (uint i = 0; i < 12; i += 4)
                ee.eeWrite32(ee.sp.UL0 + 0x120 + i, BitConverter.SingleToUInt32Bits(Number(back + i) * Number(at) + Number(back + 16 + i) * Number(at + 4)
                    + Number(back + 32 + i) * Number(at + 8) + Number(back + 48 + i)));
            ee.eeWrite32(ee.sp.UL0 + 0x12C, BitConverter.SingleToUInt32Bits(1));
        });
        Piece(0x12B100, 0x124A88, () =>
        {
            ee.ra.UL0 = 0x12B108;
            if (Read(ee.sp.UL0 + 0x218) != 0) ee.t1.SD0 = (int)(ee.sp.UL0 + 0x120);  // recorded: always without a point
        });
        // Where a limit or an aim is measured from: one of the model's bones (a helper bone's is recorded).
        Piece(0x12C920, 0x12C928, () => World(ee.v1.UL0));
        Piece(0x12BFC8, 0x12BFD0, () => World(ee.t5.UL0));
        // A third bone to stand between: the game takes two and skips the rest.
        Piece(0x12D3BC, 0x129C3C, () => { });
        // The angles read back from a limb's matrix, where the motion asks for them.
        Piece(0x12B118, 0x11B840, () =>
        {
            ee.a0.SD0 = (int)Row(0x28, 64, Read(ee.s0.UL0 + 0xC));
            ee.a1.SD0 = (int)Row(0x20, 16, Helpers() + 0x20);
            ee.ra.UL0 = 0x12B154;
        });
        Piece(0x12B154, 0x12B158, () => ee.t7.SD0 = (int)Read(ee.s0.UL0 + 4));
        // The same for a bone that's no limb.
        Piece(0x129E24, 0x129E2C, () => ee.a0.SD0 = (int)(Read(ee.s5.UL0 + 0x28) + ee.s2.UL0 * 64));
    }
}
