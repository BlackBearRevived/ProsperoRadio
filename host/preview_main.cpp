// ProsperoRadio - Headless host preview: plays a scripted tour of the interface and writes PNGs.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// usage: radio_preview <fonts dir> <output dir>
//
// Runs the real interface (src/app) against the stand-in service in
// host/fake_service.cpp, through Mesa's surfaceless EGL (llvmpipe), at a
// fixed 60 Hz. The pictures the tour names are written as <name>.ppm (the
// script turns them into PNG). With RADIO_REEL=1 every other frame is written
// too, as reel-NNNNN.ppm, for an animated clip.

#include "app/app.hpp"
#include "core/save_file.hpp"
#include "gfx/gl_program.hpp"
#include "gfx/renderer.hpp"
#include "ui/fonts.hpp"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/glcorearb.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace
{

bool open_context()
{
    auto get_platform_display = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
        eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay display =
        get_platform_display != nullptr
            ? get_platform_display(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr)
            : eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint major = 0;
    EGLint minor = 0;
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, &major, &minor) ||
        !eglBindAPI(EGL_OPENGL_API))
        return false;
    const EGLint attributes[] = {EGL_CONTEXT_MAJOR_VERSION,
                                 4,
                                 EGL_CONTEXT_MINOR_VERSION,
                                 5,
                                 EGL_CONTEXT_OPENGL_PROFILE_MASK,
                                 EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
                                 EGL_NONE};
    EGLContext context = eglCreateContext(display, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, attributes);
    return context != EGL_NO_CONTEXT &&
           eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context);
}

bool load_font(hui::gfx::Renderer &renderer, const std::string &path, hui::gfx::Font *font,
               hui::ui::FontRef *ref)
{
    std::string data;
    if (!hui::save::read_file(path, &data) || !font->load(data))
    {
        std::fprintf(stderr, "cannot load font %s\n", path.c_str());
        return false;
    }
    ref->font = font;
    ref->texture = renderer.batch().create_font_texture(*font);
    return true;
}

// A binary PPM, top row first: GL reads the bottom row first.
bool write_ppm(const std::string &path, const std::vector<unsigned char> &rgba, int width,
               int height)
{
    FILE *file = std::fopen(path.c_str(), "wb");
    if (file == nullptr)
        return false;
    std::fprintf(file, "P6\n%d %d\n255\n", width, height);
    std::vector<unsigned char> row(static_cast<std::size_t>(width) * 3);
    for (int y = height - 1; y >= 0; --y)
    {
        const unsigned char *from = rgba.data() + static_cast<std::size_t>(y) * width * 4;
        for (int x = 0; x < width; ++x)
        {
            row[static_cast<std::size_t>(x) * 3 + 0] = from[x * 4 + 0];
            row[static_cast<std::size_t>(x) * 3 + 1] = from[x * 4 + 1];
            row[static_cast<std::size_t>(x) * 3 + 2] = from[x * 4 + 2];
        }
        std::fwrite(row.data(), 1, row.size(), file);
    }
    return std::fclose(file) == 0;
}

// One step of the tour: wait, then press, then (maybe) take a picture.
struct Step
{
    int frames;          // frames to run before the press
    hui::Action press;   // Action::count: none
    hui::Direction nav;  // Direction::none: none
    const char *picture; // nullptr: none
};

constexpr hui::Action kNone = hui::Action::count;
constexpr hui::Direction kStill = hui::Direction::none;

// Popular, across the tabs to World, round the map, into a country's
// stations, on air, a spin round the world, and the signal back home.
constexpr Step kTour[] = {
    {90, kNone, kStill, "popular"},
    {10, hui::Action::page_next, kStill, nullptr},
    {12, hui::Action::page_next, kStill, nullptr},
    {12, hui::Action::page_next, kStill, nullptr},
    {12, hui::Action::page_next, kStill, nullptr},
    {12, hui::Action::page_next, kStill, nullptr},
    {100, kNone, kStill, "world-1-overview"},
    {1, hui::Action::jump_next, kStill, nullptr},
    {70, kNone, kStill, "world-2-germany"},
    {1, hui::Action::west, kStill, nullptr},
    {60, kNone, kStill, "world-3-region"},
    {1, kNone, hui::Direction::right, nullptr},
    {30, kNone, hui::Direction::down, nullptr},
    {60, kNone, kStill, "world-4-moved"},
    {1, hui::Action::confirm, kStill, nullptr},
    {24, kNone, hui::Direction::down, nullptr},
    {24, hui::Action::confirm, kStill, nullptr},
    {80, kNone, kStill, "world-5-on-air"},
    {1, hui::Action::back, kStill, nullptr},
    {20, hui::Action::west, kStill, nullptr},
    {20, hui::Action::west, kStill, nullptr},
    {40, hui::Action::north, kStill, nullptr},
    {70, kNone, kStill, "world-6-flight"},
    {150, kNone, kStill, "world-7-landed"},
    {40, hui::Action::jump_prev, kStill, nullptr},
    {14, hui::Action::jump_prev, kStill, nullptr},
    {14, hui::Action::jump_prev, kStill, nullptr},
    {14, hui::Action::jump_prev, kStill, nullptr},
    {14, hui::Action::jump_prev, kStill, nullptr},
    {14, hui::Action::jump_prev, kStill, nullptr},
    {14, hui::Action::jump_prev, kStill, nullptr},
    {14, hui::Action::west, kStill, nullptr},
    {14, hui::Action::west, kStill, nullptr},
    {90, kNone, kStill, "world-8-signal"},
    {1, hui::Action::west, kStill, nullptr},
    {14, hui::Action::west, kStill, nullptr},
    {90, kNone, kStill, "world-9-close"},
    // Back to the whole world, then Morning now (R3) and L2 / R2 in it.
    {1, hui::Action::west, kStill, nullptr},
    {60, kNone, kStill, "world-10-day-night"},
    {1, hui::Action::r3, kStill, nullptr},
    {90, kNone, kStill, "world-11-morning"},
    {1, hui::Action::jump_next, kStill, nullptr},
    {70, kNone, kStill, "world-12-morning-next"},
    // Now Playing: live rewind.
    {1, hui::Action::touch, kStill, nullptr},
    {120, kNone, kStill, "player-1-live"},
    {1, hui::Action::confirm, kStill, nullptr},
    {150, kNone, kStill, "player-2-paused"},
    {1, hui::Action::confirm, kStill, nullptr},
    {20, hui::Action::page_prev, kStill, nullptr},
    {20, hui::Action::page_prev, kStill, nullptr},
    {20, hui::Action::page_prev, kStill, nullptr},
    {8, kNone, kStill, "player-3-rewound"},
    {1, hui::Action::north, kStill, nullptr},
    {40, kNone, kStill, "player-4-clip"},
    // Now Playing names the song; R3 likes it. Then the history.
    {150, kNone, kStill, "songs-1-now-playing"},
    {1, hui::Action::r3, kStill, nullptr},
    {60, kNone, kStill, "songs-2-liked"},
    {1, hui::Action::menu, kStill, nullptr},
    {30, hui::Action::confirm, kStill, nullptr},
    {70, kNone, kStill, "songs-3-history"},
    {12, kNone, hui::Direction::down, nullptr},
    {12, kNone, hui::Direction::down, nullptr},
    {40, kNone, kStill, "songs-4-focus"},
    {1, hui::Action::west, kStill, nullptr},
    {50, kNone, kStill, "songs-5-liked-only"},
    {1, hui::Action::back, kStill, nullptr},
    {40, kNone, kStill, nullptr},
    // Sleep and wake-up: a 15-minute sleep timer and the 07:00 wake-up (the
    // made-up clock runs twenty times as fast), the dim bedside clock, then
    // the sunrise when it rings.
    {1, hui::Action::menu, kStill, nullptr},
    {30, kNone, hui::Direction::down, nullptr},
    {20, hui::Action::confirm, kStill, nullptr},
    {40, kNone, hui::Direction::right, nullptr},
    {20, kNone, hui::Direction::down, nullptr},
    {20, kNone, hui::Direction::down, nullptr},
    {20, hui::Action::confirm, kStill, nullptr},
    {50, kNone, kStill, "sleep-1-sheet"},
    {1, hui::Action::back, kStill, nullptr},
    {60, kNone, kStill, "sleep-2-header"},
    {1250, kNone, kStill, "sleep-3-dim"},
    {1250, kNone, kStill, "sleep-4-wake"},
    {600, kNone, kStill, "sleep-5-sunrise"},
};

} // namespace

int main(int argc, char **argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: %s <fonts dir> <output dir>\n", argv[0]);
        return 2;
    }
    const std::string fonts_dir = argv[1];
    const std::string output = argv[2];
    const bool reel = std::getenv("RADIO_REEL") != nullptr;
    constexpr int kWidth = 1920;
    constexpr int kHeight = 1080;

    if (!open_context())
    {
        std::fprintf(stderr, "no surfaceless EGL OpenGL 4.5 context\n");
        return 1;
    }
    hui::gfx::set_glsl_prefix("#version 450 core\n");

    hui::gfx::Renderer renderer;
    hui::gfx::Font regular;
    hui::gfx::Font semibold;
    hui::gfx::Font display;
    hui::gfx::Font mono;
    hui::ui::Fonts fonts;
    if (!renderer.init() ||
        !load_font(renderer, fonts_dir + "/inter-regular.huifont", &regular, &fonts.regular) ||
        !load_font(renderer, fonts_dir + "/inter-semibold.huifont", &semibold, &fonts.semibold) ||
        !load_font(renderer, fonts_dir + "/montserrat-medium.huifont", &display, &fonts.display) ||
        !load_font(renderer, fonts_dir + "/dejavu-sans-mono.huifont", &mono, &fonts.mono))
        return 1;
    fonts.pixel = fonts.mono;
    fonts.hand = fonts.regular;

    GLuint framebuffer = 0;
    GLuint color = 0;
    glGenFramebuffers(1, &framebuffer);
    glGenRenderbuffers(1, &color);
    glBindRenderbuffer(GL_RENDERBUFFER, color);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, kWidth, kHeight);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        return 1;
    hui::save::ensure_directory(output);

    radio::App app(fonts, renderer.glass_texture(), "1.000.011");
    radio::Frame frame;
    std::vector<unsigned char> pixels(static_cast<std::size_t>(kWidth * kHeight * 4));
    bool ok = true;

    const auto render = [&](const std::string &name)
    {
        app.draw(frame);
        renderer.batch().sync_font_texture(fonts.regular.texture, regular);
        renderer.batch().sync_font_texture(fonts.semibold.texture, semibold);
        renderer.batch().sync_font_texture(fonts.display.texture, display);
        renderer.begin();
        renderer.backdrop(frame.backdrop);
        renderer.draw(frame.scene);
        renderer.glass();
        renderer.draw(frame.overlay);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        renderer.present(framebuffer, kWidth, kHeight);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glReadPixels(0, 0, kWidth, kHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        const std::string path = output + "/" + name + ".ppm";
        ok = write_ppm(path, pixels, kWidth, kHeight) && ok;
        const GLenum error = glGetError();
        ok = ok && error == GL_NO_ERROR;
        if (name.rfind("reel-", 0) != 0)
            std::fprintf(stderr, "wrote %s: %zu shapes, %zu draw calls, GL error 0x%x\n",
                         path.c_str(), renderer.last_instances(), renderer.last_draw_calls(), error);
    };

    constexpr float kDt = 1.0f / 60.0f;
    long count = 0;
    int reel_frame = 0;
    const auto run = [&](const hui::InputFrame &input)
    {
        hui::ui::Feedback feedback;
        app.update(input, kDt, feedback);
        if (reel && count % 2 == 0)
        {
            char name[32];
            std::snprintf(name, sizeof(name), "reel-%05d", reel_frame++);
            render(name);
        }
        ++count;
    };
    for (const Step &step : kTour)
    {
        hui::InputFrame idle;
        idle.connected = true;
        for (int i = 0; i < step.frames; ++i)
            run(idle);
        if (step.press != kNone || step.nav != kStill)
        {
            hui::InputFrame input = idle;
            if (step.press != kNone)
                input.pressed = input.held = hui::action_bit(step.press);
            input.nav = step.nav;
            run(input);
        }
        if (step.picture != nullptr)
            render(step.picture);
    }
    std::fprintf(stderr, "tour: %ld frames simulated\n", count);
    return ok ? 0 : 1;
}
