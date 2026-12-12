using System;
using System.Runtime.InteropServices;
using Avalonia;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using LibVLCSharp.Shared;

namespace GalPlayer;

// 使用 LibVLC 视频回调把画面写入 WriteableBitmap，实现可自由缩放/旋转的视频元素
public sealed class VideoPlayer : IDisposable
{
    private const int VideoWidth = 640;
    private const int VideoHeight = 360;

    private readonly MediaPlayer _player;
    private readonly IntPtr _buffer;
    private readonly byte[] _staging = new byte[VideoWidth * VideoHeight * 4];
    private WriteableBitmap? _bitmap;
    private volatile bool _hasFrame;
    private readonly object _lock = new();

    public VideoPlayer(LibVLC libvlc, string path, bool muted = true)
    {
        _buffer = Marshal.AllocHGlobal(_staging.Length);
        _bitmap = new WriteableBitmap(new PixelSize(VideoWidth, VideoHeight), new Vector(96, 96),
            PixelFormat.Bgra8888, AlphaFormat.Opaque);
        _player = new MediaPlayer(libvlc);
        _player.SetVideoFormat("RV32", VideoWidth, VideoHeight, VideoWidth * 4);
        _player.SetVideoCallbacks(Lock, null, Display);
        if (muted)
            _player.Mute = true;
        _player.Volume = 0;
        var media = new Media(libvlc, path, FromType.FromPath);
        media.AddOption(":input-repeat=65535");
        _player.Play(media);
    }

    public Bitmap? Bitmap
    {
        get
        {
            lock (_lock)
            {
                return _hasFrame ? _bitmap : null;
            }
        }
    }

    public event Action? FrameReady;

    private IntPtr Lock(IntPtr opaque, IntPtr planes)
    {
        Marshal.WriteIntPtr(planes, 0, _buffer);
        return IntPtr.Zero;
    }

    private void Display(IntPtr opaque, IntPtr picture)
    {
        Marshal.Copy(_buffer, _staging, 0, _staging.Length);
        try
        {
            lock (_lock)
            {
                if (_bitmap == null)
                    return;
                using var fb = _bitmap.Lock();
                for (var y = 0; y < VideoHeight; y++)
                {
                    Marshal.Copy(_staging, y * VideoWidth * 4,
                        fb.Address + y * fb.RowBytes, VideoWidth * 4);
                }
                _hasFrame = true;
            }
        }
        catch
        {
            // 忽略帧写入异常
        }
        FrameReady?.Invoke();
    }

    public void Dispose()
    {
        try
        {
            _player.Stop();
            _player.Dispose();
        }
        catch
        {
        }
        lock (_lock)
        {
            _bitmap?.Dispose();
            _bitmap = null;
        }
        Marshal.FreeHGlobal(_buffer);
    }
}
