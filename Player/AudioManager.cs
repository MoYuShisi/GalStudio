using System;
using LibVLCSharp.Shared;

namespace GalPlayer;

// BGM / 语音 / 音效三通道，支持闪避与渐变
public sealed class AudioManager : IDisposable
{
    private readonly LibVLC _libvlc;
    private readonly MediaPlayer _bgm;
    private readonly MediaPlayer _voice;
    private readonly MediaPlayer _sfx;
    private Media? _bgmMedia;
    private Media? _voiceMedia;
    private Media? _sfxMedia;

    public string? CurrentBgmId { get; private set; }
    public double BgmBase { get; set; } = 0.65;
    public double BgmCurrent { get; private set; }
    public double DuckLevel { get; set; } = 0.35;
    public bool AutoDuck { get; set; } = true;
    public double VoiceVolume { get; set; } = 0.9;
    public double SeVolume { get; set; } = 0.8;

    public AudioManager(LibVLC libvlc)
    {
        _libvlc = libvlc;
        _bgm = new MediaPlayer(_libvlc) { Volume = 0 };
        _voice = new MediaPlayer(_libvlc) { Volume = 0 };
        _sfx = new MediaPlayer(_libvlc) { Volume = 0 };
    }

    public bool VoicePlaying => _voice.IsPlaying;

    public void PlayBgm(string path, string id, double baseVolume)
    {
        if (CurrentBgmId == id)
        {
            BgmBase = baseVolume;
            return;
        }
        _bgm.Stop();
        _bgmMedia?.Dispose();
        _bgmMedia = new Media(_libvlc, path, FromType.FromPath);
        _bgmMedia.AddOption(":input-repeat=65535");
        BgmBase = baseVolume;
        BgmCurrent = 0;
        CurrentBgmId = id;
        _bgm.Play(_bgmMedia);
    }

    public void StopBgm()
    {
        if (CurrentBgmId == null)
            return;
        _bgm.Stop();
        _bgmMedia?.Dispose();
        _bgmMedia = null;
        CurrentBgmId = null;
        BgmCurrent = 0;
    }

    public void PlayVoice(string path)
    {
        _voice.Stop();
        _voiceMedia?.Dispose();
        _voiceMedia = new Media(_libvlc, path, FromType.FromPath);
        _voice.Volume = (int)Math.Round(VoiceVolume * 100);
        _voice.Play(_voiceMedia);
    }

    public void PlaySfx(string path)
    {
        _sfx.Stop();
        _sfxMedia?.Dispose();
        _sfxMedia = new Media(_libvlc, path, FromType.FromPath);
        _sfx.Volume = (int)Math.Round(SeVolume * 100);
        _sfx.Play(_sfxMedia);
    }

    public void StopAll()
    {
        StopBgm();
        _voice.Stop();
        _sfx.Stop();
    }

    public void Tick(double dt)
    {
        var target = (AutoDuck && VoicePlaying) ? BgmBase * DuckLevel : BgmBase;
        var fade = Math.Max(0.05, DuckFadeSeconds);
        var step = dt / fade;
        if (BgmCurrent < target)
            BgmCurrent = Math.Min(target, BgmCurrent + step);
        else if (BgmCurrent > target)
            BgmCurrent = Math.Max(target, BgmCurrent - step);
        _bgm.Volume = (int)Math.Round(BgmCurrent * 100);
    }

    public double DuckFadeSeconds { get; set; } = 0.45;

    public void Dispose()
    {
        _bgm.Stop();
        _voice.Stop();
        _sfx.Stop();
        _bgmMedia?.Dispose();
        _voiceMedia?.Dispose();
        _sfxMedia?.Dispose();
        _bgm.Dispose();
        _voice.Dispose();
        _sfx.Dispose();
    }
}
