# PS4 frame stream

`Stream` transfers one bounded raster frame over a reliable byte stream. It handles partial reads and writes, rejects oversize lengths before allocating, validates the complete v2 frame and strictly increasing sequence, and leaves the previous output unchanged on errors. Its pointer-and-length write overload sends the existing raster buffer without making another vector copy. Callbacks must return a positive byte count no larger than requested; zero or a negative result ends the transfer with an I/O error. A caller must use socket timeouts or cancellation to avoid waiting forever on a stalled peer.

`NativeLoopback` is the PS4 socket adapter for a listener and client bound to `127.0.0.1:35679`. It sets 500 ms I/O timeouts and checks every socket result. `Game::LoopbackFrameSink` wraps its client and supplies `RuntimeFrameSink` callbacks. It connects only when the explicitly started runtime first publishes a frame, verifies the viewport and increasing frame sequence, and closes on any failed send. The adapter assumes the embedding process already has usable `libSceNet` state. The separate ShellUI receiver must be started independently.

The game-side publisher and ShellUI receiver are linked as separate candidates. Neither starts on PRX load, and no live game-to-ShellUI frame has been sent to the console.
