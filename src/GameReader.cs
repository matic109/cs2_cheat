using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;

namespace Cs2External
{
    internal struct Vec3
    {
        internal readonly float X, Y, Z;
        internal Vec3(float x, float y, float z) { X = x; Y = y; Z = z; }
        internal static bool Finite(float value) { return !Single.IsNaN(value) && !Single.IsInfinity(value); }
        internal bool IsFinite { get { return Finite(X) && Finite(Y) && Finite(Z); } }
        public static Vec3 operator +(Vec3 a, Vec3 b) { return new Vec3(a.X + b.X, a.Y + b.Y, a.Z + b.Z); }
        internal float Distance(Vec3 other)
        {
            double x = X - other.X, y = Y - other.Y, z = Z - other.Z;
            return (float)(Math.Sqrt(x * x + y * y + z * z) * 0.0254);
        }
    }

    internal sealed class PlayerSample
    {
        internal int Health, MaxHealth;
        internal byte Team;
        internal Vec3 Origin, Mins, Maxs;
        internal float Distance;
        internal string Name;
        internal ulong Scene;
        internal Vec3[] Pose;
        internal Visibility Visibility;
    }

    internal sealed class Frame
    {
        internal float[] Matrix;
        internal byte LocalTeam;
        internal readonly List<PlayerSample> Players = new List<PlayerSample>(64);
    }

    internal static class Projection
    {
        internal static bool Point(Vec3 point, float[] matrix, int width, int height, out PointF screen)
        {
            screen = new PointF();
            if (!point.IsFinite || matrix == null || matrix.Length != 16 || width <= 0 || height <= 0)
                return false;
            for (int i = 0; i < 16; i++) if (!Vec3.Finite(matrix[i])) return false;
            float w = matrix[12] * point.X + matrix[13] * point.Y + matrix[14] * point.Z + matrix[15];
            if (!Vec3.Finite(w) || w < 0.01f) return false;
            float x = matrix[0] * point.X + matrix[1] * point.Y + matrix[2] * point.Z + matrix[3];
            float y = matrix[4] * point.X + matrix[5] * point.Y + matrix[6] * point.Z + matrix[7];
            float sx = (x / w + 1) * width * 0.5f;
            float sy = (1 - y / w) * height * 0.5f;
            if (!Vec3.Finite(sx) || !Vec3.Finite(sy)) return false;
            screen = new PointF(sx, sy);
            return true;
        }

        internal static bool Box(PlayerSample player, float[] matrix, int width, int height, out RectangleF box)
        {
            box = new RectangleF();
            float left = Single.MaxValue, top = Single.MaxValue;
            float right = Single.MinValue, bottom = Single.MinValue;
            if (player.Pose != null && player.Pose.Length == Skeleton.Count)
            {
                // Render bones follow the animated player, including the crouched head and knees.
                foreach (Vec3 joint in player.Pose)
                {
                    for (int corner = 0; corner < 8; corner++)
                    {
                        Vec3 padding = new Vec3((corner & 1) == 0 ? -4 : 4,
                            (corner & 2) == 0 ? -4 : 4, (corner & 4) == 0 ? -4 : 4);
                        PointF point;
                        if (!Point(joint + padding, matrix, width, height, out point)) return false;
                        left = Math.Min(left, point.X); right = Math.Max(right, point.X);
                        top = Math.Min(top, point.Y); bottom = Math.Max(bottom, point.Y);
                    }
                }
            }
            else
            {
                for (int corner = 0; corner < 8; corner++)
                {
                    Vec3 offset = new Vec3((corner & 1) == 0 ? player.Mins.X : player.Maxs.X,
                        (corner & 2) == 0 ? player.Mins.Y : player.Maxs.Y,
                        (corner & 4) == 0 ? player.Mins.Z : player.Maxs.Z);
                    PointF point;
                    if (!Point(player.Origin + offset, matrix, width, height, out point)) return false;
                    left = Math.Min(left, point.X); right = Math.Max(right, point.X);
                    top = Math.Min(top, point.Y); bottom = Math.Max(bottom, point.Y);
                }
            }
            if (right < 0 || bottom < 0 || left > width || top > height ||
                right - left < 2 || bottom - top < 2 || right - left > width * 4f || bottom - top > height * 4f)
                return false;
            box = RectangleF.FromLTRB(left, top, right, bottom);
            return true;
        }
    }

    internal sealed class GameReader
    {
        private readonly Offsets offsets;
        private uint stride;
        private uint localIndex;
        private readonly Dictionary<ulong, CachedName> names = new Dictionary<ulong, CachedName>();
        private readonly Dictionary<uint, IdentityChunk> chunks = new Dictionary<uint, IdentityChunk>();
        private readonly byte[] pawnBytes = new byte[16384], sceneBytes = new byte[4096], hullBytes = new byte[256];
        private readonly uint pawnFirst, sceneFirst, hullFirst;
        private readonly int pawnSize, sceneSize, hullSize;
        private int generation;

        private sealed class IdentityChunk
        {
            internal byte[] Bytes;
            internal int Generation;
            internal bool Readable;
        }

        private struct PawnState
        {
            internal ulong Scene, Collision;
            internal uint Controller;
            internal int Health, MaxHealth;
            internal byte Team, Life;
        }

        private struct SceneState
        {
            internal Vec3 Origin;
            internal ulong Bones;
            internal byte Dormant;
        }

        private sealed class CachedName
        {
            internal string Value;
            internal uint PawnHandle;
            internal long Expires;
        }

        internal GameReader(Offsets offsets)
        {
            this.offsets = offsets;
            Span(new uint[] { offsets.SceneNode, offsets.Collision, offsets.Controller, offsets.Health,
                offsets.MaxHealth, offsets.Team, offsets.LifeState }, new uint[] { 8, 8, 4, 4, 4, 1, 1 },
                pawnBytes.Length, out pawnFirst, out pawnSize);
            Span(new uint[] { offsets.Origin, offsets.Dormant, offsets.ModelState + offsets.BoneArray },
                new uint[] { 12, 1, 8 }, sceneBytes.Length, out sceneFirst, out sceneSize);
            Span(new uint[] { offsets.Mins, offsets.Maxs }, new uint[] { 12, 12 },
                hullBytes.Length, out hullFirst, out hullSize);
        }

        private static void Span(uint[] fields, uint[] sizes, int limit, out uint first, out int size)
        {
            first = UInt32.MaxValue;
            uint end = 0;
            for (int i = 0; i < fields.Length; i++)
            {
                first = Math.Min(first, fields[i]);
                end = Math.Max(end, fields[i] + sizes[i]);
            }
            size = end - first <= limit ? (int)(end - first) : 0;
        }

        private bool Pawn(ProcessMemory memory, ulong address, out PawnState state)
        {
            state = new PawnState();
            if (pawnSize == 0 || !memory.Bytes(address, pawnFirst, pawnBytes, pawnSize)) return false;
            state.Scene = BitConverter.ToUInt64(pawnBytes, (int)(offsets.SceneNode - pawnFirst));
            state.Collision = BitConverter.ToUInt64(pawnBytes, (int)(offsets.Collision - pawnFirst));
            state.Controller = BitConverter.ToUInt32(pawnBytes, (int)(offsets.Controller - pawnFirst));
            state.Health = BitConverter.ToInt32(pawnBytes, (int)(offsets.Health - pawnFirst));
            state.MaxHealth = BitConverter.ToInt32(pawnBytes, (int)(offsets.MaxHealth - pawnFirst));
            state.Team = pawnBytes[(int)(offsets.Team - pawnFirst)];
            state.Life = pawnBytes[(int)(offsets.LifeState - pawnFirst)];
            return true;
        }

        private static Vec3 Vector(byte[] bytes, int start)
        {
            return new Vec3(BitConverter.ToSingle(bytes, start), BitConverter.ToSingle(bytes, start + 4),
                BitConverter.ToSingle(bytes, start + 8));
        }

        private bool Scene(ProcessMemory memory, ulong address, out SceneState state)
        {
            state = new SceneState();
            if (sceneSize == 0 || !memory.Bytes(address, sceneFirst, sceneBytes, sceneSize)) return false;
            state.Origin = Vector(sceneBytes, (int)(offsets.Origin - sceneFirst));
            state.Dormant = sceneBytes[(int)(offsets.Dormant - sceneFirst)];
            state.Bones = BitConverter.ToUInt64(sceneBytes, (int)(offsets.ModelState + offsets.BoneArray - sceneFirst));
            return state.Origin.IsFinite;
        }

        private bool Hull(ProcessMemory memory, ulong address, out Vec3 mins, out Vec3 maxs)
        {
            mins = maxs = new Vec3();
            if (hullSize == 0 || !memory.Bytes(address, hullFirst, hullBytes, hullSize)) return false;
            mins = Vector(hullBytes, (int)(offsets.Mins - hullFirst));
            maxs = Vector(hullBytes, (int)(offsets.Maxs - hullFirst));
            return mins.IsFinite && maxs.IsFinite;
        }

        private bool Entity(ProcessMemory memory, ulong list, uint index, uint entryStride, out ulong entity)
        {
            entity = 0;
            // CEntityHandle: low 15 bits are the index; chunks hold 512 identities.
            index &= 0x7FFF;
            if (index == 0) return false;
            uint key = (entryStride << 16) | (index >> 9);
            IdentityChunk cached;
            if (!chunks.TryGetValue(key, out cached))
            {
                if (chunks.Count >= 16) chunks.Clear();
                cached = new IdentityChunk { Bytes = new byte[entryStride * 512] };
                chunks[key] = cached;
            }
            if (cached.Generation != generation)
            {
                cached.Generation = generation;
                ulong chunk;
                cached.Readable = memory.Pointer(list, offsets.ChunkOffset + 8 * (index >> 9), out chunk) &&
                    ProcessMemory.IsPointer(chunk) && memory.Bytes(chunk, 0, cached.Bytes, cached.Bytes.Length);
            }
            if (!cached.Readable) return false;
            entity = BitConverter.ToUInt64(cached.Bytes, (int)(entryStride * (index & 0x1FF)));
            return ProcessMemory.IsPointer(entity);
        }

        private bool MatchesLayout(ProcessMemory memory, ulong list, ulong controller, ulong pawn,
            uint candidate, uint index)
        {
            ulong resolved, resolvedPawn;
            uint pawnHandle;
            return Entity(memory, list, index, candidate, out resolved) && resolved == controller &&
                memory.UInt32(controller, offsets.PlayerPawn, out pawnHandle) && pawnHandle != UInt32.MaxValue &&
                Entity(memory, list, pawnHandle, candidate, out resolvedPawn) && resolvedPawn == pawn;
        }

        private bool FindLayout(ProcessMemory memory, ulong list, ulong controller, ulong pawn)
        {
            if (stride != 0 && MatchesLayout(memory, list, controller, pawn, stride, localIndex)) return true;
            stride = 0;
            foreach (uint candidate in offsets.Strides)
            {
                for (uint index = 1; index <= offsets.MaxPlayers; index++)
                {
                    if (!MatchesLayout(memory, list, controller, pawn, candidate, index)) continue;
                    stride = candidate;
                    localIndex = index;
                    return true;
                }
            }
            return false;
        }

        private string Name(ProcessMemory memory, ulong controller, uint pawnHandle, long now)
        {
            CachedName cached;
            if (names.TryGetValue(controller, out cached) && cached.PawnHandle == pawnHandle && now < cached.Expires)
                return cached.Value;
            if (names.Count >= offsets.MaxPlayers) names.Clear();
            string value = memory.PlayerName(controller, offsets.Name);
            names[controller] = new CachedName { Value = value, PawnHandle = pawnHandle,
                Expires = now + Stopwatch.Frequency / 2 };
            return value;
        }

        private Visibility Spotting(ProcessMemory memory, ulong pawn)
        {
            if (localIndex < 1 || localIndex > 64) return Visibility.Unknown;
            uint word;
            uint position = localIndex - 1;
            if (!memory.UInt32(pawn, offsets.SpottedState + offsets.SpottedByMask + 4 * (position >> 5), out word))
                return Visibility.Unknown;
            return (word & (1U << (int)(position & 31))) != 0 ? Visibility.Spotted : Visibility.Unspotted;
        }

        internal bool RefreshCamera(ProcessMemory memory, ulong client, Frame frame)
        {
            float[] matrix;
            if (!memory.Matrix(client, offsets.ViewMatrix, out matrix) ||
                (matrix[12] == 0 && matrix[13] == 0 && matrix[14] == 0 && matrix[15] == 0))
            {
                frame.Matrix = null;
                return false;
            }
            frame.Matrix = matrix;
            return true;
        }

        internal bool Capture(ProcessMemory memory, ulong client, out Frame frame, out string status)
        {
            frame = null;
            if (generation == Int32.MaxValue) { chunks.Clear(); generation = 0; }
            generation++;
            status = "Game data unavailable. Refresh offsets after a CS2 update.";
            ulong list, localPawn, localController;
            if (!memory.Pointer(client, offsets.EntityList, out list) ||
                !memory.Pointer(client, offsets.LocalPawn, out localPawn) ||
                !memory.Pointer(client, offsets.LocalController, out localController)) return false;
            if (list == 0 || localPawn == 0 || localController == 0)
            {
                status = "Join a map and spawn to display players.";
                return false;
            }
            if (!ProcessMemory.IsPointer(list) || !ProcessMemory.IsPointer(localPawn) ||
                !ProcessMemory.IsPointer(localController)) return false;
            Frame next = new Frame();
            long now = Stopwatch.GetTimestamp();
            PawnState localState;
            SceneState localScene;
            if (!Pawn(memory, localPawn, out localState) || (localState.Team != 2 && localState.Team != 3) ||
                !Scene(memory, localState.Scene, out localScene)) return false;
            next.LocalTeam = localState.Team;
            if (!FindLayout(memory, list, localController, localPawn))
            {
                status = "Entity layout mismatch. Update offsets before continuing.";
                return false;
            }
            for (uint index = 1; index <= offsets.MaxPlayers; index++)
            {
                ulong controller, pawn, owner;
                uint pawnHandle;
                PawnState state;
                SceneState scene;
                Vec3 mins, maxs;
                if (!Entity(memory, list, index, stride, out controller) || controller == localController ||
                    !memory.UInt32(controller, offsets.PlayerPawn, out pawnHandle) || pawnHandle == UInt32.MaxValue ||
                    !Entity(memory, list, pawnHandle, stride, out pawn) || pawn == localPawn ||
                    !Pawn(memory, pawn, out state) ||
                    !Entity(memory, list, state.Controller, stride, out owner) || owner != controller ||
                    state.Life != 0 || state.Health <= 0 || state.Health > 10000 ||
                    state.MaxHealth <= 0 || state.MaxHealth > 10000 || (state.Team != 2 && state.Team != 3) ||
                    !Scene(memory, state.Scene, out scene) || scene.Dormant != 0 ||
                    !Hull(memory, state.Collision, out mins, out maxs)) continue;
                // Implausible hulls indicate stale offsets, not a drawable box.
                if (maxs.X <= mins.X || maxs.Y <= mins.Y || maxs.Z <= mins.Z ||
                    maxs.X - mins.X > 256 || maxs.Y - mins.Y > 256 || maxs.Z - mins.Z > 256) continue;
                float distance = scene.Origin.Distance(localScene.Origin);
                if (!Vec3.Finite(distance)) continue;
                Vec3[] pose = null;
                memory.Bones(scene.Bones, offsets.BoneStride, offsets.BoneIndices, scene.Origin, out pose);
                next.Players.Add(new PlayerSample { Health = state.Health, MaxHealth = state.MaxHealth, Team = state.Team,
                    Origin = scene.Origin, Mins = mins, Maxs = maxs, Distance = distance,
                    Name = Name(memory, controller, pawnHandle, now), Scene = state.Scene,
                    Pose = pose, Visibility = Spotting(memory, pawn) });
            }
            // Revalidate the local references so a map transition cannot publish an old frame.
            ulong finalList, finalPawn, finalController;
            if (!memory.Pointer(client, offsets.EntityList, out finalList) || finalList != list ||
                !memory.Pointer(client, offsets.LocalPawn, out finalPawn) || finalPawn != localPawn ||
                !memory.Pointer(client, offsets.LocalController, out finalController) || finalController != localController)
                return false;
            // Read the camera after entity sampling, rather than one frame before it.
            if (!RefreshCamera(memory, client, next)) return false;
            frame = next;
            int missingPoses = 0;
            foreach (PlayerSample player in next.Players) if (player.Pose == null) missingPoses++;
            status = "Connected | " + next.Players.Count + " players" +
                (missingPoses > 0 ? " | " + missingPoses + " poses unavailable" : " | poses ready");
            return true;
        }
    }
}
