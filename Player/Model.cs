using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;
using Avalonia.Media.Imaging;

namespace GalPlayer;

public class GalStage
{
    public int w { get; set; } = 1920;
    public int h { get; set; } = 1080;
}

public class GalSettings
{
    public double textSpeed { get; set; } = 28;
    public string accent { get; set; } = "#5b78ff";
    public bool vignette { get; set; } = true;
    public bool showHud { get; set; } = true;
    public double voice { get; set; } = 0.9;
    public double bgmVolume { get; set; } = 0.65;
    public double seVolume { get; set; } = 0.8;
    public bool autoDuck { get; set; } = true;
    public double duckLevel { get; set; } = 0.35;
    public int duckFade { get; set; } = 450;
}

public class GalAction
{
    public string type { get; set; } = "none";
    public string sceneId { get; set; } = "";
    public string targetId { get; set; } = "";
    public string? assetId { get; set; }
    public string url { get; set; } = "";
}

public class GalTransition
{
    public string id { get; set; } = "";
    public string name { get; set; } = "转场";
    public string type { get; set; } = "fade";
    public int duration { get; set; } = 450;
    public string ease { get; set; } = "ease-in-out";
    public string color { get; set; } = "#000000";
}

public class GalKey
{
    public double t { get; set; }
    public double v { get; set; }
}

public class GalPoint
{
    public double x { get; set; }
    public double y { get; set; }
}

public class GalAnimCfg
{
    public string preset { get; set; } = "none";
    public int duration { get; set; } = 700;
    public int delay { get; set; }
    public bool loop { get; set; }
    public string ease { get; set; } = "ease-out";
    public Dictionary<string, List<GalKey>> keys { get; set; } = new();
}

public class GalElement
{
    public string id { get; set; } = "";
    public string type { get; set; } = "shape";
    public string name { get; set; } = "";
    public double x { get; set; }
    public double y { get; set; }
    public double w { get; set; } = 300;
    public double h { get; set; } = 200;
    public double rotation { get; set; }
    public double opacity { get; set; } = 1;
    public bool visible { get; set; } = true;
    public bool locked { get; set; }
    public string fillType { get; set; } = "solid";
    public string fill { get; set; } = "#eef2ff";
    public string gradientFrom { get; set; } = "#dbe4ff";
    public string gradientTo { get; set; } = "#ffe4f3";
    public double gradientAngle { get; set; } = 135;
    public string stroke { get; set; } = "#4f6bfa";
    public double strokeWidth { get; set; }
    public double radius { get; set; } = 16;
    public bool shadowOn { get; set; }
    public string shadowColor { get; set; } = "#1b2233";
    public double shadowBlur { get; set; } = 24;
    public double shadowX { get; set; }
    public double shadowY { get; set; } = 10;
    public double blur { get; set; }
    public string text { get; set; } = "";
    public string font { get; set; } = "sans";
    public double fontSize { get; set; } = 32;
    public int weight { get; set; } = 600;
    public bool italic { get; set; }
    public string color { get; set; } = "#1b2233";
    public string align { get; set; } = "left";
    public double lineHeight { get; set; } = 1.6;
    public double letterSpacing { get; set; }
    public bool textShadow { get; set; }
    public double textStrokeWidth { get; set; }
    public string textStrokeColor { get; set; } = "#1b2233";
    public string bgColor { get; set; } = "transparent";
    public double paddingX { get; set; }
    public double paddingY { get; set; }
    public string? assetId { get; set; }
    public string fit { get; set; } = "contain";
    public bool flipX { get; set; }
    public bool flipY { get; set; }
    public string mask { get; set; } = "soft";
    public bool videoLoop { get; set; } = true;
    public bool autoplay { get; set; } = true;
    public bool muted { get; set; } = true;
    public double playbackRate { get; set; } = 1;
    public string shape { get; set; } = "rect";
    public List<GalPoint> points { get; set; } = new();
    public string brush { get; set; } = "pen";
    public GalAction action { get; set; } = new();
    public string anim { get; set; } = "none";
    public GalAnimCfg animCfg { get; set; } = new();
    public string animOut { get; set; } = "none";
    public bool startHidden { get; set; }
    public string bind { get; set; } = "";
}

public class GalChoice
{
    public string id { get; set; } = "";
    public string text { get; set; } = "";

    [JsonPropertyName("goto")]
    public string Goto { get; set; } = "";
}

public class GalLine
{
    public string id { get; set; } = "";
    public string speaker { get; set; } = "";
    public string text { get; set; } = "";

    [JsonPropertyName("goto")]
    public string Goto { get; set; } = "";

    public string? voice { get; set; }
    public string? sfx { get; set; }
    public string? bgm { get; set; }
    public double? bgmVol { get; set; }
    public int bgmFade { get; set; } = 600;
    public bool? duck { get; set; }
    public string showEl { get; set; } = "";
    public string hideEl { get; set; } = "";
    public string transition { get; set; } = "";
    public List<GalChoice> choices { get; set; } = new();
}

public class GalBackground
{
    public string type { get; set; } = "image";
    public string color { get; set; } = "#f7e9df";
    public string from { get; set; } = "#ffd8b8";
    public string to { get; set; } = "#8d9be8";
    public double angle { get; set; } = 160;
    public string? assetId { get; set; }
    public string fit { get; set; } = "cover";
    public double dim { get; set; } = 0.04;
    public double blur { get; set; }
    public bool muted { get; set; } = true;
    public bool loop { get; set; } = true;
}

public class GalScene
{
    public string id { get; set; } = "";
    public string name { get; set; } = "";
    public GalBackground bg { get; set; } = new();
    public string transition { get; set; } = "fade";
    public string? bgm { get; set; }
    public double? bgmVolume { get; set; }
    public string next { get; set; } = "";
    public double flowX { get; set; } = -99999;
    public double flowY { get; set; } = -99999;
    public List<GalElement> elements { get; set; } = new();
    public List<GalLine> lines { get; set; } = new();
}

public class GalComponent
{
    public string id { get; set; } = "";
    public string name { get; set; } = "";
    public List<GalElement> elements { get; set; } = new();
}

public class GalAsset
{
    public string id { get; set; } = "";
    public string name { get; set; } = "";
    public string type { get; set; } = "image";
    public string data { get; set; } = "";
}

// 兼容 assets 为数组或 { "as_xxx": {...} } 对象两种结构
public class AssetListConverter : JsonConverter<List<GalAsset>>
{
    public override List<GalAsset> Read(ref Utf8JsonReader reader, Type typeToConvert,
        JsonSerializerOptions options)
    {
        var list = new List<GalAsset>();
        if (reader.TokenType == JsonTokenType.StartArray)
        {
            using var doc = JsonDocument.ParseValue(ref reader);
            foreach (var item in doc.RootElement.EnumerateArray())
            {
                var asset = item.Deserialize<GalAsset>(options);
                if (asset != null)
                    list.Add(asset);
            }
        }
        else if (reader.TokenType == JsonTokenType.StartObject)
        {
            using var doc = JsonDocument.ParseValue(ref reader);
            foreach (var prop in doc.RootElement.EnumerateObject())
            {
                var asset = prop.Value.Deserialize<GalAsset>(options);
                if (asset == null)
                    continue;
                if (string.IsNullOrEmpty(asset.id))
                    asset.id = prop.Name;
                list.Add(asset);
            }
        }
        return list;
    }

    public override void Write(Utf8JsonWriter writer, List<GalAsset> value,
        JsonSerializerOptions options)
    {
        JsonSerializer.Serialize(writer, value, options);
    }
}

public class GalProject
{
    public string format { get; set; } = "galstudio";
    public int version { get; set; } = 1;
    public string id { get; set; } = "";
    public string name { get; set; } = "未命名工程";
    public string author { get; set; } = "";
    public GalStage stage { get; set; } = new();
    public string? coverAssetId { get; set; }
    public string startSceneId { get; set; } = "";
    public string titleSceneId { get; set; } = "";
    public string endingSceneId { get; set; } = "";
    public GalSettings settings { get; set; } = new();
    public List<GalComponent> components { get; set; } = new();
    public List<GalAsset> assets { get; set; } = new();
    public List<GalScene> scenes { get; set; } = new();
    public List<GalTransition> transitions { get; set; } = new();
    public string defaultSceneTransition { get; set; } = "builtin:fade";
    public string defaultLineTransition { get; set; } = "builtin:none";
    public string defaultChapterTransition { get; set; } = "builtin:fade";

    public GalScene? Scene(string? id) => scenes.FirstOrDefault(s => s.id == id);
    public GalAsset? Asset(string? id) => assets.FirstOrDefault(a => a.id == id);
}

// ============================================================
//  素材缓存
// ============================================================
public class AssetStore : IDisposable
{
    private readonly GalProject _project;
    private readonly Dictionary<string, Bitmap> _images = new();
    private readonly Dictionary<string, string> _media = new();
    private readonly string _tempDir;

    public AssetStore(GalProject project)
    {
        _project = project;
        _tempDir = Path.Combine(Path.GetTempPath(), "GalStudioPlayer", string.IsNullOrEmpty(project.id) ? "game" : project.id);
        Directory.CreateDirectory(_tempDir);
        foreach (var asset in project.assets)
        {
            try
            {
                var bytes = Decode(asset.data);
                if (bytes == null || bytes.Length == 0)
                    continue;
                if (asset.type == "image")
                {
                    _images[asset.id] = new Bitmap(new MemoryStream(bytes));
                }
                else if (asset.type == "audio" || asset.type == "video")
                {
                    var ext = ExtensionFor(asset);
                    if (ext == ".wav")
                        bytes = NormalizeWav(bytes);
                    var path = Path.Combine(_tempDir, asset.id + ext);
                    if (!File.Exists(path) || new FileInfo(path).Length != bytes.Length)
                        File.WriteAllBytes(path, bytes);
                    _media[asset.id] = path;
                }
            }
            catch
            {
                // 单个素材失败不影响整体
            }
        }
    }

    public static byte[]? Decode(string? dataUrl)
    {
        if (string.IsNullOrEmpty(dataUrl))
            return null;
        var comma = dataUrl.IndexOf(',');
        if (comma < 0)
            return null;
        try
        {
            return Convert.FromBase64String(dataUrl.Substring(comma + 1));
        }
        catch
        {
            return null;
        }
    }

    // 有些 TTS 服务返回流式 WAV，RIFF 与 data 块长度写成 0xFFFFFFFF，
    // 严格的解码器会判定文件无效导致没有声音，这里按实际字节数修正。
    private static byte[] NormalizeWav(byte[] data)
    {
        if (data.Length < 44 || data[0] != (byte)'R' || data[1] != (byte)'I'
            || data[2] != (byte)'F' || data[3] != (byte)'F')
            return data;
        var copy = (byte[])data.Clone();

        void Put(int at, long value)
        {
            var v = (uint)Math.Clamp(value, 0, uint.MaxValue);
            copy[at] = (byte)(v & 0xFF);
            copy[at + 1] = (byte)((v >> 8) & 0xFF);
            copy[at + 2] = (byte)((v >> 16) & 0xFF);
            copy[at + 3] = (byte)((v >> 24) & 0xFF);
        }

        Put(4, copy.Length - 8);
        var pos = 12;
        while (pos + 8 <= copy.Length)
        {
            var id = System.Text.Encoding.ASCII.GetString(copy, pos, 4);
            if (id == "data")
            {
                Put(pos + 4, copy.Length - pos - 8);
                break;
            }
            var len = (long)BitConverter.ToUInt32(copy, pos + 4);
            if (len <= 0 || pos + 8 + len > copy.Length)
                break;
            pos += 8 + (int)len + (int)(len & 1);
        }
        return copy;
    }

    private static string ExtensionFor(GalAsset a)
    {
        var mime = "";
        var semi = a.data.IndexOf(';');
        if (a.data.StartsWith("data:") && semi > 5)
            mime = a.data.Substring(5, semi - 5).ToLowerInvariant();
        if (a.type == "video")
            return mime.Contains("webm") ? ".webm" : mime.Contains("quicktime") ? ".mov" : ".mp4";
        if (mime.Contains("wav")) return ".wav";
        if (mime.Contains("ogg")) return ".ogg";
        if (mime.Contains("flac")) return ".flac";
        if (mime.Contains("mp4") || mime.Contains("m4a") || mime.Contains("aac")) return ".m4a";
        return ".mp3";
    }

    public Bitmap? Image(string? id)
    {
        if (string.IsNullOrEmpty(id))
            return null;
        return _images.TryGetValue(id, out var bmp) ? bmp : null;
    }

    public string? MediaPath(string? id)
    {
        if (string.IsNullOrEmpty(id))
            return null;
        return _media.TryGetValue(id, out var path) ? path : null;
    }

    public void Dispose()
    {
        foreach (var bmp in _images.Values)
            bmp.Dispose();
        _images.Clear();
    }
}

// ============================================================
//  存档
// ============================================================
public class SaveData
{
    public string sceneId { get; set; } = "";
    public int lineIndex { get; set; } = -1;
    public Dictionary<string, bool> visible { get; set; } = new();
    public string? bgm { get; set; }
    public double bgmVolume { get; set; } = 0.65;
    public string savedAt { get; set; } = "";
}

public class SaveManager
{
    private readonly string _dir;

    public SaveManager(GalProject project)
    {
        var root = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            "GalStudio", "Saves",
            string.IsNullOrEmpty(project.id) ? "game" : project.id);
        Directory.CreateDirectory(root);
        _dir = root;
    }

    public string SlotPath(int slot) => Path.Combine(_dir, $"slot{slot}.json");

    public void Save(int slot, SaveData data)
    {
        data.savedAt = DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss");
        File.WriteAllText(SlotPath(slot), JsonSerializer.Serialize(data, JsonOptions));
    }

    public SaveData? Load(int slot)
    {
        var path = SlotPath(slot);
        if (!File.Exists(path))
            return null;
        try
        {
            return JsonSerializer.Deserialize<SaveData>(File.ReadAllText(path), JsonOptions);
        }
        catch
        {
            return null;
        }
    }

    public SaveData? LoadLatest()
    {
        SaveData? best = null;
        DateTime bestTime = DateTime.MinValue;
        for (var i = 1; i <= 3; i++)
        {
            var path = SlotPath(i);
            if (!File.Exists(path))
                continue;
            var time = File.GetLastWriteTime(path);
            if (time <= bestTime)
                continue;
            bestTime = time;
            best = Load(i);
        }
        return best;
    }

    public string Describe(int slot)
    {
        var data = Load(slot);
        return data == null ? "（空）" : data.savedAt;
    }

    public static readonly JsonSerializerOptions JsonOptions = new()
    {
        WriteIndented = true,
        PropertyNameCaseInsensitive = true,
        Converters = { new AssetListConverter() }
    };
}
