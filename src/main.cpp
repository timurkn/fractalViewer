#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>

struct View {
    double centerX  = -0.75;
    double centerY  =  0.0;
    double scale    =  1.25;
    int    maxIter  =  1000;
    bool   autoIter =  true;
};

static View   g_view;
static View   g_home;

static bool   g_dragging = false;
static double g_lastX = 0.0, g_lastY = 0.0;

static int    g_winW = 1200, g_winH = 800;
static int    g_fbW  = 1200, g_fbH = 800;

static bool   g_dirty = true;
static double g_lastChangeTime = -10.0;

static GLuint g_fbo = 0, g_fboTex = 0;
static int    g_fboW = 0, g_fboH = 0;

static const int    kInteractDownscale = 3;
static const double kSettleSeconds     = 0.15;
static bool         g_blur = true;

static void markChanged() { g_dirty = true; g_lastChangeTime = glfwGetTime(); }

static const char* kFractalNames[] = { "Mandelbrot", "Julia", "Burning Ship", "Tricorn" };
static const char* kPaletteNames[] = { "Rainbow", "Fire", "Ice", "Grayscale" };
static const int    kFractalCount  = 4;
static const int    kPaletteCount  = 4;

static int    g_fractal = 0;
static int    g_palette = 0;
static double g_juliaCX = -0.8;
static double g_juliaCY =  0.156;

static const char* kVertexSrc = R"GLSL(
#version 410 core
void main() {
    vec2 verts[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
    gl_Position = vec4(verts[gl_VertexID], 0.0, 1.0);
}
)GLSL";

static const char* kFragmentSrc = R"GLSL(
#version 410 core
out vec4 FragColor;

uniform dvec2  uCenter;
uniform double uScale;
uniform double uAspect;
uniform vec2   uResolution;
uniform int    uMaxIter;
uniform int    uFractal;
uniform int    uPalette;
uniform dvec2  uJuliaC;

vec3 colorize(float mu) {
    float t = mu * 0.1;
    if (uPalette == 0) {
        return vec3(0.5 + 0.5 * sin(t * 6.2831 + 0.0),
                    0.5 + 0.5 * sin(t * 6.2831 + 2.094),
                    0.5 + 0.5 * sin(t * 6.2831 + 4.188));
    } else if (uPalette == 1) {
        return vec3(0.5) + vec3(0.5) * cos(6.2831 * (t + vec3(0.00, 0.12, 0.20)));
    } else if (uPalette == 2) {
        return vec3(0.5) + vec3(0.5) * cos(6.2831 * (t + vec3(0.55, 0.62, 0.70)));
    } else {
        return vec3(0.5 + 0.5 * sin(t * 6.2831));
    }
}

void main() {
    dvec2 uv = dvec2(gl_FragCoord.xy) / dvec2(uResolution);

    dvec2 p;
    p.x = uCenter.x + (uv.x - 0.5lf) * 2.0lf * uScale * uAspect;
    p.y = uCenter.y + (uv.y - 0.5lf) * 2.0lf * uScale;

    dvec2 c;
    double x, y;
    if (uFractal == 1) {
        x = p.x; y = p.y;
        c = uJuliaC;
    } else {
        x = 0.0lf; y = 0.0lf;
        c = p;
    }

    double x2 = x * x, y2 = y * y;
    int iter = 0;
    while (x2 + y2 <= 4.0lf && iter < uMaxIter) {
        if (uFractal == 2) {
            y = 2.0lf * abs(x) * abs(y) + c.y;
            x = x2 - y2 + c.x;
        } else if (uFractal == 3) {
            y = -2.0lf * x * y + c.y;
            x = x2 - y2 + c.x;
        } else {
            y = 2.0lf * x * y + c.y;
            x = x2 - y2 + c.x;
        }
        x2 = x * x;
        y2 = y * y;
        ++iter;
    }

    if (iter >= uMaxIter) {
        FragColor = vec4(0.0, 0.0, 0.0, 1.0);
    } else {
        float mag = float(sqrt(x2 + y2));
        float mu  = float(iter) + 1.0 - log(log(mag)) / log(2.0);
        FragColor = vec4(colorize(mu), 1.0);
    }
}
)GLSL";

static GLuint compileShader(GLenum type, const char* src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader compile error (%s):\n%s\n",
                     type == GL_VERTEX_SHADER ? "vertex" : "fragment", log);
        std::exit(1);
    }
    return sh;
}

static GLuint linkProgram(const char* vs, const char* fs) {
    GLuint v = compileShader(GL_VERTEX_SHADER, vs);
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs);
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Program link error:\n%s\n", log);
        std::exit(1);
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

static int autoIterCount(double scale) {
    double depth = std::log10(g_home.scale / scale);
    return int(800.0 + 220.0 * std::max(0.0, depth));
}

static void updateTitle(GLFWwindow* win) {
    char extra[64] = "";
    if (g_fractal == 1)
        std::snprintf(extra, sizeof(extra), " c=(%.4g, %.4g)", g_juliaCX, g_juliaCY);

    char buf[320];
    double zoom = g_home.scale / g_view.scale;
    std::snprintf(buf, sizeof(buf),
        "Fractal Viewer  |  %s%s  |  %s  |  zoom x%.3g  |  iter %d%s%s",
        kFractalNames[g_fractal], extra, kPaletteNames[g_palette],
        zoom, g_view.maxIter, g_view.autoIter ? " auto" : "",
        g_blur ? "" : "  |  sharp");
    glfwSetWindowTitle(win, buf);
}

static void defaultViewFor(int fractal, double& cx, double& cy, double& scale) {
    switch (fractal) {
        case 1:  cx =  0.0;  cy =  0.0; scale = 1.5;  break;
        case 2:  cx = -0.5;  cy = -0.5; scale = 1.4;  break;
        case 3:  cx =  0.0;  cy =  0.0; scale = 1.8;  break;
        default: cx = -0.75; cy =  0.0; scale = 1.25; break;
    }
}

static void applyFractal(GLFWwindow* win, int fractal) {
    g_fractal = ((fractal % kFractalCount) + kFractalCount) % kFractalCount;
    double cx, cy, sc;
    defaultViewFor(g_fractal, cx, cy, sc);
    g_view.centerX = cx;
    g_view.centerY = cy;
    g_view.scale   = sc;
    g_home = g_view;
    if (g_view.autoIter) g_view.maxIter = autoIterCount(g_view.scale);
    updateTitle(win);
    markChanged();
}

static void cursorToComplex(double mx, double my, double& outX, double& outY) {
    double aspect = double(g_fbW) / double(g_fbH);
    double uvx = mx / double(g_winW);
    double uvy = 1.0 - my / double(g_winH);
    outX = g_view.centerX + (uvx - 0.5) * 2.0 * g_view.scale * aspect;
    outY = g_view.centerY + (uvy - 0.5) * 2.0 * g_view.scale;
}

static void framebufferSizeCallback(GLFWwindow*, int w, int h) {
    g_fbW = w > 1 ? w : 1;
    g_fbH = h > 1 ? h : 1;
    glViewport(0, 0, g_fbW, g_fbH);
    markChanged();
}

static void windowSizeCallback(GLFWwindow*, int w, int h) {
    g_winW = w > 1 ? w : 1;
    g_winH = h > 1 ? h : 1;
}

static void scrollCallback(GLFWwindow* win, double, double yoff) {
    double mx, my;
    glfwGetCursorPos(win, &mx, &my);

    double px, py;
    cursorToComplex(mx, my, px, py);

    g_view.scale *= std::pow(0.85, yoff);

    double aspect = double(g_fbW) / double(g_fbH);
    double uvx = mx / double(g_winW);
    double uvy = 1.0 - my / double(g_winH);
    g_view.centerX = px - (uvx - 0.5) * 2.0 * g_view.scale * aspect;
    g_view.centerY = py - (uvy - 0.5) * 2.0 * g_view.scale;

    if (g_view.autoIter) g_view.maxIter = autoIterCount(g_view.scale);
    updateTitle(win);
    markChanged();
}

static void mouseButtonCallback(GLFWwindow* win, int button, int action, int) {
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        if (action == GLFW_PRESS) {
            g_dragging = true;
            glfwGetCursorPos(win, &g_lastX, &g_lastY);
        } else if (action == GLFW_RELEASE) {
            g_dragging = false;
        }
    } else if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_PRESS) {
        if (g_fractal == 1) {
            double mx, my;
            glfwGetCursorPos(win, &mx, &my);
            cursorToComplex(mx, my, g_juliaCX, g_juliaCY);
            updateTitle(win);
            markChanged();
        }
    }
}

static void cursorPosCallback(GLFWwindow* win, double mx, double my) {
    if (!g_dragging) return;
    double dx = mx - g_lastX;
    double dy = my - g_lastY;
    g_lastX = mx;
    g_lastY = my;

    double aspect = double(g_fbW) / double(g_fbH);
    double worldPerPxX = 2.0 * g_view.scale * aspect / double(g_winW);
    double worldPerPxY = 2.0 * g_view.scale / double(g_winH);

    g_view.centerX -= dx * worldPerPxX;
    g_view.centerY += dy * worldPerPxY;
    updateTitle(win);
    markChanged();
}

static void keyCallback(GLFWwindow* win, int key, int, int action, int mods) {
    if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
    switch (key) {
        case GLFW_KEY_ESCAPE:
            glfwSetWindowShouldClose(win, GLFW_TRUE);
            break;
        case GLFW_KEY_F:
            applyFractal(win, g_fractal + 1);
            break;
        case GLFW_KEY_C:
            g_palette = (g_palette + 1) % kPaletteCount;
            updateTitle(win);
            markChanged();
            break;
        case GLFW_KEY_B:
            g_blur = !g_blur;
            updateTitle(win);
            markChanged();
            break;
        case GLFW_KEY_LEFT:
        case GLFW_KEY_RIGHT:
        case GLFW_KEY_UP:
        case GLFW_KEY_DOWN: {
            if (g_fractal == 1) {
                double step = (mods & GLFW_MOD_SHIFT) ? 0.001 : 0.01;
                if (key == GLFW_KEY_LEFT)  g_juliaCX -= step;
                if (key == GLFW_KEY_RIGHT) g_juliaCX += step;
                if (key == GLFW_KEY_DOWN)  g_juliaCY -= step;
                if (key == GLFW_KEY_UP)    g_juliaCY += step;
                updateTitle(win);
                markChanged();
            }
            break;
        }
        case GLFW_KEY_R:
            g_view = g_home;
            updateTitle(win);
            markChanged();
            break;
        case GLFW_KEY_EQUAL:
        case GLFW_KEY_KP_ADD:
            g_view.autoIter = false;
            g_view.maxIter = int(g_view.maxIter * 1.25) + 1;
            updateTitle(win);
            markChanged();
            break;
        case GLFW_KEY_MINUS:
        case GLFW_KEY_KP_SUBTRACT:
            g_view.autoIter = false;
            g_view.maxIter = std::max(16, int(g_view.maxIter / 1.25));
            updateTitle(win);
            markChanged();
            break;
        case GLFW_KEY_A:
            g_view.autoIter = !g_view.autoIter;
            if (g_view.autoIter) g_view.maxIter = autoIterCount(g_view.scale);
            updateTitle(win);
            markChanged();
            break;
        case GLFW_KEY_SPACE:
            std::printf("center = (%.17g, %.17g)  scale = %.17g  zoom = x%.4g  iter = %d\n",
                        g_view.centerX, g_view.centerY, g_view.scale,
                        g_home.scale / g_view.scale, g_view.maxIter);
            std::fflush(stdout);
            break;
        default: break;
    }
}

static void ensureFbo(int w, int h) {
    if (g_fbo == 0)    glGenFramebuffers(1, &g_fbo);
    if (g_fboTex == 0) glGenTextures(1, &g_fboTex);
    if (w == g_fboW && h == g_fboH) return;

    glBindTexture(GL_TEXTURE_2D, g_fboTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_fboTex, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    g_fboW = w; g_fboH = h;
}

int main() {
    if (!glfwInit()) {
        std::fprintf(stderr, "Failed to initialize GLFW\n");
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);

    GLFWwindow* win = glfwCreateWindow(g_winW, g_winH, "Fractal Viewer", nullptr, nullptr);
    if (!win) {
        std::fprintf(stderr, "Failed to create an OpenGL 4.1 window/context\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to load OpenGL function pointers via GLAD\n");
        glfwTerminate();
        return 1;
    }

    if (!GLAD_GL_ARB_gpu_shader_fp64 && !GLAD_GL_VERSION_4_0) {
        std::fprintf(stderr,
            "This GPU/driver does not support double precision (fp64) in shaders.\n");
        glfwTerminate();
        return 1;
    }

    glfwGetFramebufferSize(win, &g_fbW, &g_fbH);
    glViewport(0, 0, g_fbW, g_fbH);

    g_home = g_view;

    glfwSetFramebufferSizeCallback(win, framebufferSizeCallback);
    glfwSetWindowSizeCallback(win, windowSizeCallback);
    glfwSetScrollCallback(win, scrollCallback);
    glfwSetMouseButtonCallback(win, mouseButtonCallback);
    glfwSetCursorPosCallback(win, cursorPosCallback);
    glfwSetKeyCallback(win, keyCallback);

    GLuint program = linkProgram(kVertexSrc, kFragmentSrc);

    GLuint vao = 0;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    GLint locCenter  = glGetUniformLocation(program, "uCenter");
    GLint locScale   = glGetUniformLocation(program, "uScale");
    GLint locAspect  = glGetUniformLocation(program, "uAspect");
    GLint locRes     = glGetUniformLocation(program, "uResolution");
    GLint locIter    = glGetUniformLocation(program, "uMaxIter");
    GLint locFractal = glGetUniformLocation(program, "uFractal");
    GLint locPalette = glGetUniformLocation(program, "uPalette");
    GLint locJuliaC  = glGetUniformLocation(program, "uJuliaC");

    glUseProgram(program);
    updateTitle(win);

    while (!glfwWindowShouldClose(win)) {
        glfwWaitEventsTimeout(g_dirty ? (1.0 / 120.0) : 0.25);
        if (!g_dirty) continue;

        double now = glfwGetTime();
        bool active = g_dragging || (now - g_lastChangeTime) < kSettleSeconds;
        int  factor = active ? kInteractDownscale : 1;

        int lowW = (g_fbW + factor - 1) / factor;
        int lowH = (g_fbH + factor - 1) / factor;
        if (lowW < 1) lowW = 1;
        if (lowH < 1) lowH = 1;

        ensureFbo(g_fbW, g_fbH);

        double aspect = double(g_fbW) / double(g_fbH);
        glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
        glViewport(0, 0, lowW, lowH);
        glUniform2d(locCenter, g_view.centerX, g_view.centerY);
        glUniform1d(locScale, g_view.scale);
        glUniform1d(locAspect, aspect);
        glUniform2f(locRes, float(lowW), float(lowH));
        glUniform1i(locIter, g_view.maxIter);
        glUniform1i(locFractal, g_fractal);
        glUniform1i(locPalette, g_palette);
        glUniform2d(locJuliaC, g_juliaCX, g_juliaCY);
        glClear(GL_COLOR_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        glBindFramebuffer(GL_READ_FRAMEBUFFER, g_fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBlitFramebuffer(0, 0, lowW, lowH, 0, 0, g_fbW, g_fbH,
                          GL_COLOR_BUFFER_BIT, g_blur ? GL_LINEAR : GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        glfwSwapBuffers(win);

        if (!active) g_dirty = false;
    }

    glDeleteTextures(1, &g_fboTex);
    glDeleteFramebuffers(1, &g_fbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(program);
    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}
