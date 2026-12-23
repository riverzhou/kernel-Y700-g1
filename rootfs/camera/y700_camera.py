#!/usr/bin/env python3
"""Y700 相机 — a small GTK4 front-end for the home-grown V4L2 helper."""

import io
import os
import select
import subprocess
import sys
import threading
import time
from datetime import datetime

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Gdk", "4.0")
from gi.repository import Gdk, GLib, Gtk  # noqa: E402
from PIL import Image  # noqa: E402


HELPER = "/usr/local/bin/y700-cam"
ROTATIONS = (0, 90, 180, 270)

CSS = b"""
window, .camera-root { background: #0d0d0f; color: #f5f5f5; }
.camera-bar { padding: 12px; background: #19191d; }
.camera-button { min-height: 38px; padding: 4px 16px; border-radius: 20px; }
.shutter-button { background: #e5484d; color: white; font-weight: 700; }
.camera-status { color: #c8c8cf; padding: 6px 14px; font-size: 13px; }
.camera-preview { background: #000; }
"""


def read_exact(stream, n):
    out = bytearray()
    while len(out) < n:
        chunk = stream.read(n - len(out))
        if not chunk:
            return None
        out += chunk
    return bytes(out)


def read_ppm(stream):
    """Read one P6 frame; None on EOF or malformed data."""
    header = stream.readline()
    if not header:
        return None
    if header.strip() != b"P6":
        return None
    dims = stream.readline().split()
    if len(dims) != 2:
        return None
    w, h = map(int, dims)
    maxval = stream.readline().strip()
    if maxval != b"255":
        return None
    raw = read_exact(stream, w * h * 3)
    if raw is None:
        return None
    return w, h, raw


class CameraWindow(Gtk.Window):
    def __init__(self, loop):
        super().__init__(
            title="Y700 相机",
            default_width=1100,
            default_height=740,
        )
        self.main_loop = loop
        self.set_size_request(640, 480)
        css = Gtk.CssProvider()
        css.load_from_data(CSS)
        Gtk.StyleContext.add_provider_for_display(
            self.get_display(), css, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
        )

        self.camera = "front"
        self.rotation_index = 0
        self.run_id = 0
        self.proc = None
        self.thread = None
        self.latest_image = None
        self.latest_lock = threading.Lock()
        self.pending_frame = None
        self.idle_scheduled = False
        self.closing = False
        self.capture_busy = False
        self.fps_frames = 0
        self.fps_t0 = time.monotonic()
        self.fps_value = 0.0
        self.recording = False
        self.record_proc = None
        self.record_log = None
        self.record_path = None
        self.record_frames = 0

        root = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        root.set_hexpand(True)
        root.set_vexpand(True)
        self.set_child(root)

        self.preview = Gtk.Picture()
        self.preview.set_hexpand(True)
        self.preview.set_vexpand(True)
        self.preview.set_content_fit(Gtk.ContentFit.CONTAIN)
        self.preview.set_can_shrink(True)
        self.preview.add_css_class("camera-preview")
        root.append(self.preview)

        self.status = Gtk.Label(label="正在启动相机…")
        self.status.set_xalign(0)
        self.status.add_css_class("camera-status")
        self.status.set_hexpand(True)
        root.append(self.status)

        bar = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=10)
        bar.add_css_class("camera-bar")
        root.append(bar)

        self.switch_button = Gtk.Button(label="切换前后摄像头")
        self.switch_button.add_css_class("camera-button")
        self.switch_button.connect("clicked", self.on_switch_clicked)
        bar.append(self.switch_button)

        self.rotate_button = Gtk.Button(label="旋转画面")
        self.rotate_button.add_css_class("camera-button")
        self.rotate_button.connect("clicked", self.on_rotate_clicked)
        bar.append(self.rotate_button)

        self.refocus_button = Gtk.Button(label="重新对焦")
        self.refocus_button.add_css_class("camera-button")
        self.refocus_button.connect("clicked", self.on_refocus_clicked)
        bar.append(self.refocus_button)

        self.record_button = Gtk.Button(label="开始录像")
        self.record_button.add_css_class("camera-button")
        self.record_button.connect("clicked", self.on_record_clicked)
        bar.append(self.record_button)

        spacer = Gtk.Box()
        spacer.set_hexpand(True)
        bar.append(spacer)

        self.shutter = Gtk.Button(label="拍照")
        self.shutter.add_css_class("camera-button")
        self.shutter.add_css_class("shutter-button")
        self.shutter.connect("clicked", self.on_shutter_clicked)
        bar.append(self.shutter)

        self.connect("close-request", self.on_close)
        self.start_preview()

    # ---------- preview process management ----------
    def _camera_label(self):
        return "前摄 S5K4H7" if self.camera == "front" else "后摄 OV13B10"

    def _stop_preview(self):
        self.run_id += 1
        proc, self.proc = self.proc, None
        if proc is not None:
            try:
                proc.terminate()
            except Exception:
                pass
            try:
                proc.wait(timeout=1.0)
            except Exception:
                try:
                    proc.kill()
                except Exception:
                    pass

    def _spawn_preview(self, run_id, autofocus=False):
        rotation = ROTATIONS[self.rotation_index]
        attempts = 0
        while not self.closing and self.run_id == run_id:
            attempts += 1
            args = [
                HELPER,
                "--camera",
                self.camera,
                "--preview",
                "--iters",
                "0",
                "--rotation",
                str(rotation),
                "--out",
                "-",
            ]
            if self.camera == "rear" and autofocus:
                args.append("--autofocus")
            try:
                proc = subprocess.Popen(
                    args,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.DEVNULL,
                )
            except OSError as ex:
                GLib.idle_add(self._set_status, f"无法启动相机：{ex}")
                return
            self.proc = proc
            first = True
            while not self.closing and self.run_id == run_id:
                try:
                    ready, _, _ = select.select([proc.stdout], [], [], 8.0 if first else 15.0)
                except Exception:
                    ready = []
                if not ready:
                    break
                frame = read_ppm(proc.stdout)
                if frame is None:
                    break
                first = False
                w, h, raw = frame
                img = Image.frombytes("RGB", (w, h), raw)
                with self.latest_lock:
                    self.latest_image = img
                self._queue_ui_frame(img)
                record_proc = self.record_proc
                if record_proc is not None and self.recording:
                    try:
                        record_proc.stdin.write(
                            f"P6\n{w} {h}\n255\n".encode("ascii") + raw
                        )
                        self.record_frames += 1
                    except (BrokenPipeError, OSError, ValueError):
                        self._finish_recording("录像编码器异常退出")
            try:
                proc.terminate()
            except Exception:
                pass
            try:
                proc.wait(timeout=1.0)
            except Exception:
                try:
                    proc.kill()
                except Exception:
                    pass
            if self.proc is proc:
                self.proc = None
            if self.recording:
                self._finish_recording("预览中断，录像已保存")
            if self.closing or self.run_id != run_id:
                return
            if attempts >= 3:
                GLib.idle_add(
                    self._set_status,
                    f"{self._camera_label()} 启动失败，请查看 /usr/local/bin/y700-cam",
                )
                return
            time.sleep(0.6)
            GLib.idle_add(self._set_status, f"正在重试 {self._camera_label()}…")

    def start_preview(self, autofocus=False):
        self._stop_preview()
        run_id = self.run_id
        self.fps_frames = 0
        self.fps_t0 = time.monotonic()
        self.fps_value = 0.0
        self._set_status(f"正在启动 {self._camera_label()}…")
        self.thread = threading.Thread(
            target=self._spawn_preview, args=(run_id, autofocus), daemon=True
        )
        self.thread.start()

    def _set_status(self, text):
        self.status.set_label(text)
        return False

    def _queue_ui_frame(self, img):
        with self.latest_lock:
            self.pending_frame = img
            if self.idle_scheduled:
                return
            self.idle_scheduled = True
        GLib.idle_add(self._drain_frame)

    def _drain_frame(self):
        with self.latest_lock:
            pending = self.pending_frame
            self.pending_frame = None
            self.idle_scheduled = False
        if pending is None or self.closing:
            return False
        w, h = pending.size
        img = pending.copy()
        # Fit into a ~960x600 box for cheap texture uploads and scrolling-free UI.
        img.thumbnail((960, 600), Image.Resampling.BILINEAR)
        texture = Gdk.MemoryTexture.new(
            img.width,
            img.height,
            Gdk.MemoryFormat.R8G8B8,
            GLib.Bytes.new(img.tobytes()),
            img.width * 3,
        )
        self.preview.set_paintable(texture)
        self.fps_frames += 1
        now = time.monotonic()
        if now - self.fps_t0 >= 2.0:
            self.fps_value = self.fps_frames / (now - self.fps_t0)
            self.fps_frames = 0
            self.fps_t0 = now
        self._set_status(
            f"{self._camera_label()}  ·  {w}×{h}  ·  旋转 {ROTATIONS[self.rotation_index]}°"
            f"  ·  {self.fps_value:.1f} fps"
        )
        return False

    # ---------- buttons ----------
    def on_switch_clicked(self, _button):
        if self.capture_busy or self.recording:
            if self.recording:
                self._set_status("正在录像，请先停止录像")
            return
        self.camera = "rear" if self.camera == "front" else "front"
        self.start_preview()

    def on_rotate_clicked(self, _button):
        if self.capture_busy or self.recording:
            if self.recording:
                self._set_status("正在录像，请先停止录像")
            return
        self.rotation_index = (self.rotation_index + 1) % len(ROTATIONS)
        self.start_preview()

    def on_refocus_clicked(self, _button):
        if self.capture_busy or self.recording:
            if self.recording:
                self._set_status("正在录像，请先停止录像")
            return
        # Normal open/switch must not block on the ~2.7s AF sweep.  Only the
        # explicit "重新对焦" button pays for a fresh sweep.
        self.start_preview(autofocus=(self.camera == "rear"))

    def _picture_out_dir(self):
        pictures = GLib.get_user_special_dir(GLib.UserDirectory.DIRECTORY_PICTURES)
        out_dir = os.path.join(pictures or os.path.expanduser("~"), "Y700 Camera")
        os.makedirs(out_dir, exist_ok=True)
        return out_dir

    def on_shutter_clicked(self, _button):
        """Shutter always takes a native full-resolution still (AF on rear)."""
        if self.capture_busy or self.recording:
            if self.recording:
                self._set_status("正在录像，请先停止录像")
            return
        self.capture_busy = True
        camera = self.camera
        rotation = ROTATIONS[self.rotation_index]
        self._stop_preview()
        self._set_status("正在拍摄最高画质照片，请稍候…")
        args = [
            HELPER,
            "--camera", camera,
            "--full",
            "--rotation", str(rotation),
            "--out", "-",
        ]
        if camera == "rear":
            args.append("--autofocus")
        threading.Thread(target=self._photo_worker, args=(args,), daemon=True).start()

    def _photo_worker(self, args):
        try:
            proc = None
            # Prefer the EGL/GLES demosaic path; a GPU error or stall falls
            # back to the long-standing CPU path without breaking the shutter.
            try:
                proc = subprocess.run(
                    args + ["--gpu"], stdout=subprocess.PIPE,
                    stderr=subprocess.PIPE, timeout=20
                )
            except subprocess.TimeoutExpired:
                proc = None
            if proc is None or proc.returncode != 0 or not proc.stdout.startswith(b"P6"):
                proc = subprocess.run(
                    args, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=120
                )
            if proc.returncode != 0 or not proc.stdout.startswith(b"P6"):
                raise RuntimeError(f"y700-cam 退出码 {proc.returncode}")
            img = Image.open(io.BytesIO(proc.stdout))
            img.load()
            img = img.convert("RGB")
            out_dir = self._picture_out_dir()
            name = datetime.now().strftime("IMG_%Y%m%d_%H%M%S.jpg")
            path = os.path.join(out_dir, name)
            img.save(path, "JPEG", quality=92, optimize=True)
            gpu_used = b"isp(gpu)" in (proc.stderr or b"")
            print(f"photo: {'gpu' if gpu_used else 'cpu'} demosaic, "
                  f"{img.width}x{img.height} -> {path}", file=sys.stderr, flush=True)
            self._photo_done(
                f"已保存最高画质照片（{'GPU 去马赛克' if gpu_used else 'CPU 去马赛克'}，"
                f"{img.width}×{img.height}）：{path}"
            )
        except Exception as ex:
            self._photo_done(f"拍照失败：{ex}")

    def _photo_done(self, message):
        self.capture_busy = False
        if self.closing:
            return False
        self.start_preview()
        self._set_status(message)
        return False

    # ---------- video recording (hardware H.264) ----------
    def on_record_clicked(self, _button):
        if self.capture_busy:
            return
        if self.recording:
            self._finish_recording()
            return
        if self.latest_image is None:
            self._set_status("还没有收到画面，请稍等")
            return
        out_dir = self._picture_out_dir()
        path = os.path.join(out_dir, datetime.now().strftime("VID_%Y%m%d_%H%M%S.mp4"))
        log_path = f"/tmp/y700-camera-ffmpeg-{os.getuid()}.log"
        try:
            logf = open(log_path, "wb")
            cmd = [
                "ffmpeg", "-hide_banner", "-loglevel", "error",
                "-f", "image2pipe", "-vcodec", "ppm", "-framerate", "30",
                "-i", "-", "-f", "pulse", "-i", "default",
                "-map", "0:v", "-map", "1:a",
                # IRIS needs width%128==0, height%16==0.  Pad (centred), never crop.
                "-vf", "pad=ceil(iw/128)*128:ceil(ih/16)*16:(ow-iw)/2:(oh-ih)/2:black",
                "-pix_fmt", "nv12", "-c:v", "h264_v4l2m2m", "-b:v", "6M",
                "-c:a", "aac", "-b:a", "128k", "-shortest",
                "-y", path,
            ]
            proc = subprocess.Popen(
                cmd, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL,
                stderr=logf, bufsize=0,
            )
        except OSError as ex:
            self._set_status(f"无法启动录像：{ex}")
            return
        self.recording = True
        self.record_proc = proc
        self.record_log = logf
        self.record_path = path
        self.record_frames = 0
        self.record_button.set_label("停止录像")
        self._set_status("正在录像（硬件 H.264 + AAC 麦克风）…")

    def _finish_recording(self, message=None):
        """Close the ffmpeg pipe; safe to call from the preview thread."""
        proc, self.record_proc = self.record_proc, None
        if proc is None:
            return
        self.recording = False
        try:
            proc.stdin.close()
        except Exception:
            pass
        try:
            rc = proc.wait(timeout=10)
        except Exception:
            proc.kill()
            try:
                rc = proc.wait(timeout=2)
            except Exception:
                rc = -1
        logf, self.record_log = self.record_log, None
        if logf is not None:
            try:
                logf.close()
            except Exception:
                pass
        path = self.record_path
        frames = self.record_frames
        if message is None:
            if rc == 0 and path and os.path.exists(path) and os.path.getsize(path) > 0:
                message = f"录像已保存（{frames} 帧，硬件 H.264 + AAC）：{path}"
            else:
                message = f"录像保存失败（ffmpeg rc={rc}）：{path or ''}"
        GLib.idle_add(self._recording_done, message)

    def _recording_done(self, message):
        self.record_button.set_label("开始录像")
        self._set_status(message)
        return False

    def on_close(self, _window):
        self.closing = True
        if self.recording:
            self._finish_recording("正在保存录像…")
        self._stop_preview()
        self.main_loop.quit()
        return False


if __name__ == "__main__":
    Gtk.init()
    loop = GLib.MainLoop()
    window = CameraWindow(loop)
    window.present()
    loop.run()
