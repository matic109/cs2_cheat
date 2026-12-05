using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;

namespace Cs2External
{
    internal static class Ini
    {
        internal static bool TryRead(string path, out Dictionary<string, string> values, out string error)
        {
            values = new Dictionary<string, string>(StringComparer.Ordinal);
            error = null;
            try
            {
                // Bound the read itself, including a file changed after it was opened.
                char[] buffer = new char[65537];
                int count;
                using (StreamReader reader = new StreamReader(path, Encoding.UTF8, true))
                    count = reader.ReadBlock(buffer, 0, buffer.Length);
                if (count > 65536) { error = "Configuration exceeds 64 KiB."; return false; }
                string[] lines = new string(buffer, 0, count).Split('\n');
                for (int i = 0; i < lines.Length; i++)
                {
                    string line = lines[i].Trim();
                    if (line.Length == 0 || line.StartsWith("#", StringComparison.Ordinal) ||
                        line.StartsWith(";", StringComparison.Ordinal)) continue;
                    int separator = line.IndexOf('=');
                    if (separator <= 0 || separator == line.Length - 1)
                    {
                        error = "Invalid configuration line " + (i + 1) + ".";
                        return false;
                    }
                    string key = line.Substring(0, separator).Trim();
                    string value = line.Substring(separator + 1).Trim();
                    if (key.Length > 96 || value.Length > 256 || values.ContainsKey(key))
                    {
                        error = "Duplicate or oversized configuration key: " + key;
                        return false;
                    }
                    values.Add(key, value);
                }
                return true;
            }
            catch (IOException ex) { error = ex.Message; return false; }
            catch (UnauthorizedAccessException ex) { error = ex.Message; return false; }
        }

        internal static bool Number(string text, out uint value)
        {
            if (text.StartsWith("0x", StringComparison.OrdinalIgnoreCase))
                return UInt32.TryParse(text.Substring(2), NumberStyles.AllowHexSpecifier,
                    CultureInfo.InvariantCulture, out value);
            return UInt32.TryParse(text, NumberStyles.None, CultureInfo.InvariantCulture, out value);
        }
    }

    internal sealed class Offsets
    {
        internal uint EntityList, LocalPawn, LocalController, ViewMatrix;
        internal uint PlayerPawn, Controller, Health, MaxHealth, Team, LifeState;
        internal uint SceneNode, Origin, Dormant, Name, Collision, Mins, Maxs;
        internal uint ModelState, BoneArray, BoneStride, SpottedState, SpottedByMask;
        internal int[] BoneIndices;
        internal uint ChunkOffset;
        internal int MaxPlayers;
        internal uint[] Strides;
        internal string Source;

        internal static bool TryLoad(string path, out Offsets offsets, out string error)
        {
            offsets = null;
            Dictionary<string, string> data;
            if (!Ini.TryRead(path, out data, out error)) return false;
            string[] names = { "dwEntityList", "dwLocalPlayerPawn", "dwLocalPlayerController",
                "dwViewMatrix", "m_hPlayerPawn", "m_hController", "m_iHealth", "m_iMaxHealth",
                "m_iTeamNum", "m_lifeState", "m_pGameSceneNode", "m_vecAbsOrigin", "m_bDormant",
                "m_iszPlayerName", "m_pCollision", "m_vecMins", "m_vecMaxs", "entity_chunk_offset",
                "max_players", "m_modelState", "bone_array_offset", "bone_stride",
                "m_entitySpottedState", "m_bSpottedByMask" };
            uint[] numbers = new uint[names.Length];
            for (int i = 0; i < names.Length; i++)
            {
                string raw;
                uint ceiling = i < 4 ? 0x20000000U : 0x100000U;
                if (!data.TryGetValue(names[i], out raw) || !Ini.Number(raw, out numbers[i]) ||
                    numbers[i] > ceiling || (i < 4 && numbers[i] == 0))
                {
                    error = "Missing or invalid offset: " + names[i];
                    return false;
                }
            }
            if (numbers[17] > 256 || numbers[17] % 8 != 0 || numbers[18] < 1 || numbers[18] > 128)
            {
                error = "Invalid entity-list bounds.";
                return false;
            }
            if (numbers[21] < 12 || numbers[21] > 64 || numbers[21] % 4 != 0)
            {
                error = "Invalid bone stride.";
                return false;
            }
            string boneList;
            if (!data.TryGetValue("bone_indices", out boneList))
            {
                error = "Missing bone_indices.";
                return false;
            }
            string[] boneParts = boneList.Split(',');
            if (boneParts.Length != Skeleton.Count) { error = "Expected 16 body joints."; return false; }
            int[] boneIndices = new int[boneParts.Length];
            for (int i = 0; i < boneParts.Length; i++)
            {
                uint index;
                if (!Ini.Number(boneParts[i].Trim(), out index) || index > 127)
                { error = "Invalid bone index."; return false; }
                boneIndices[i] = (int)index;
            }
            string candidates;
            if (!data.TryGetValue("entity_stride_candidates", out candidates))
            {
                error = "Missing entity_stride_candidates.";
                return false;
            }
            string[] parts = candidates.Split(',');
            if (parts.Length < 1 || parts.Length > 4) { error = "Invalid stride count."; return false; }
            uint[] strides = new uint[parts.Length];
            for (int i = 0; i < parts.Length; i++)
            {
                if (!Ini.Number(parts[i].Trim(), out strides[i]) || strides[i] < 16 ||
                    strides[i] > 512 || strides[i] % 8 != 0)
                {
                    error = "Invalid entity stride.";
                    return false;
                }
            }
            string source;
            data.TryGetValue("dump_timestamp", out source);
            offsets = new Offsets {
                EntityList = numbers[0], LocalPawn = numbers[1], LocalController = numbers[2],
                ViewMatrix = numbers[3], PlayerPawn = numbers[4], Controller = numbers[5],
                Health = numbers[6], MaxHealth = numbers[7], Team = numbers[8], LifeState = numbers[9],
                SceneNode = numbers[10], Origin = numbers[11], Dormant = numbers[12], Name = numbers[13],
                Collision = numbers[14], Mins = numbers[15], Maxs = numbers[16],
                ChunkOffset = numbers[17], MaxPlayers = (int)numbers[18], Strides = strides,
                ModelState = numbers[19], BoneArray = numbers[20], BoneStride = numbers[21],
                SpottedState = numbers[22], SpottedByMask = numbers[23], BoneIndices = boneIndices,
                Source = source ?? "unknown"
            };
            return true;
        }
    }

    internal sealed class Settings
    {
        internal bool Enabled = true, Boxes = true, Names = true, Health = true, Distances = true;
        internal bool Glow = true, VisibilityColors = true, StreamerMode;
        internal bool Teammates;
        internal int MaxDistance = 300;
        internal bool AimEnabled, AimWallCheck = true, AimTeamCheck = true, AimToggle, AimDrawFov = true;
        internal int AimParts = 1, AimKey = 2, AimFov = 120, AimSmoothing = 8;

        internal void CopyFrom(Settings other)
        {
            Enabled = other.Enabled; Boxes = other.Boxes; Names = other.Names; Health = other.Health;
            Distances = other.Distances; Teammates = other.Teammates; MaxDistance = other.MaxDistance;
            Glow = other.Glow; VisibilityColors = other.VisibilityColors; StreamerMode = other.StreamerMode;
            AimEnabled = other.AimEnabled; AimWallCheck = other.AimWallCheck; AimTeamCheck = other.AimTeamCheck;
            AimToggle = other.AimToggle; AimDrawFov = other.AimDrawFov; AimParts = other.AimParts; AimKey = other.AimKey;
            AimFov = other.AimFov; AimSmoothing = other.AimSmoothing;
        }

        internal static Settings Load(string path)
        {
            Settings settings = new Settings();
            Dictionary<string, string> data;
            string error;
            if (!Ini.TryRead(path, out data, out error)) return settings;
            settings.Enabled = GetBool(data, "enabled", true);
            settings.Boxes = GetBool(data, "boxes", true);
            settings.Names = GetBool(data, "names", true);
            settings.Health = GetBool(data, "health", true);
            settings.Distances = GetBool(data, "distances", true);
            settings.Teammates = GetBool(data, "teammates", false);
            settings.Glow = GetBool(data, "glow", true);
            settings.VisibilityColors = GetBool(data, "spotting_colors", true);
            settings.StreamerMode = GetBool(data, "streamer_mode", false);
            string raw;
            int distance;
            if (data.TryGetValue("max_distance_m", out raw) && Int32.TryParse(raw,
                NumberStyles.None, CultureInfo.InvariantCulture, out distance) && distance >= 0 && distance <= 1000)
                settings.MaxDistance = distance;
            settings.AimEnabled = GetBool(data, "aim_enabled", false);
            settings.AimWallCheck = GetBool(data, "aim_wall_check", true);
            settings.AimTeamCheck = GetBool(data, "aim_team_check", true);
            settings.AimToggle = GetBool(data, "aim_toggle", false);
            settings.AimDrawFov = GetBool(data, "aim_draw_fov", true);
            settings.AimParts = GetInt(data, "aim_parts", 1, 0, 63);
            settings.AimKey = GetInt(data, "aim_key", 2, 1, 254);
            if (!AimControls.KeyAllowed(settings.AimKey)) settings.AimKey = 2;
            settings.AimFov = GetInt(data, "aim_fov_px", 120, 10, 600);
            settings.AimSmoothing = GetInt(data, "aim_smoothing", 8, 1, 30);
            return settings;
        }

        private static int GetInt(Dictionary<string, string> data, string key, int fallback, int minimum, int maximum)
        {
            string raw;
            int value;
            return data.TryGetValue(key, out raw) && Int32.TryParse(raw, NumberStyles.None,
                CultureInfo.InvariantCulture, out value) && value >= minimum && value <= maximum ? value : fallback;
        }

        private static bool GetBool(Dictionary<string, string> data, string key, bool fallback)
        {
            string raw;
            bool result;
            return data.TryGetValue(key, out raw) && Boolean.TryParse(raw, out result) ? result : fallback;
        }

        internal bool Save(string path, out string error)
        {
            error = null;
            string text = String.Format(CultureInfo.InvariantCulture,
                "# Built by Olivia — https://discord.gg/TuYdwURgMH\n" +
                "enabled={0}\nboxes={1}\nnames={2}\nhealth={3}\ndistances={4}\nteammates={5}\nmax_distance_m={6}\nglow={7}\nspotting_colors={8}\n" +
                "aim_enabled={9}\naim_wall_check={10}\naim_team_check={11}\naim_toggle={12}\naim_draw_fov={13}\n" +
                "aim_parts={14}\naim_key={15}\naim_fov_px={16}\naim_smoothing={17}\nstreamer_mode={18}\n",
                Enabled, Boxes, Names, Health, Distances, Teammates, MaxDistance, Glow, VisibilityColors,
                AimEnabled, AimWallCheck, AimTeamCheck, AimToggle, AimDrawFov, AimParts, AimKey, AimFov, AimSmoothing, StreamerMode);
            try
            {
                string temporary = path + ".tmp";
                File.WriteAllText(temporary, text, new UTF8Encoding(false));
                if (File.Exists(path)) File.Replace(temporary, path, null);
                else File.Move(temporary, path);
                return true;
            }
            catch (IOException ex) { error = ex.Message; return false; }
            catch (UnauthorizedAccessException ex) { error = ex.Message; return false; }
        }
    }
}
