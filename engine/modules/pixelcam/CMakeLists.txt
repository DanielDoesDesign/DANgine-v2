# dangine_pixelcam: the pixel camera (docs/engine/pixelcam.md). An orthographic camera that zooms by
# the frame's internal resolution, snaps to whole texels and hides the snap with a sub-pixel blit
# offset, a smooth-pixel upscale, a screen-sized UI layer after the blit, and world-to-screen
# projection for overlays. Only games with the pixel-art look link it (Squadfare).
dangine_module(pixelcam
    src/pixel_math.cpp
    src/pixel_camera.cpp
    src/screen_sprite.cpp
)
