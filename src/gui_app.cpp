#include "forge/gui_model.hpp"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <GLFW/glfw3.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace {

struct Ui {
    forge::GuiState state;
    char source[1024]{};
    char output[1024]{};
    std::thread worker;
    std::thread background;
    std::mutex mutex;
    std::atomic<bool> running{false};
};

void copy_field(char* dest, std::size_t n, const std::string& value) {
    std::snprintf(dest, n, "%s", value.c_str());
}

std::string pick_folder() {
#ifdef _WIN32
    // Native dialog via PowerShell keeps the GUI free of extra COM setup.
    FILE* pipe = _popen(
        "powershell -NoProfile -Command \"Add-Type -AssemblyName System.Windows.Forms; "
        "$d = New-Object System.Windows.Forms.FolderBrowserDialog; "
        "if ($d.ShowDialog() -eq 'OK') { $d.SelectedPath }\"",
        "r");
#elif defined(__APPLE__)
    FILE* pipe = popen(
        "osascript -e 'POSIX path of (choose folder with prompt \"Choose a folder\")'", "r");
#else
    FILE* pipe = popen("zenity --file-selection --directory 2>/dev/null", "r");
#endif
    if (!pipe) return {};
    char buf[1024]{};
    std::string path;
    if (fgets(buf, sizeof(buf), pipe)) path = buf;
#ifdef _WIN32
    _pclose(pipe);
#else
    pclose(pipe);
#endif
    while (!path.empty() && (path.back() == '\n' || path.back() == '\r')) path.pop_back();
    return path;
}

void open_path(const std::string& path) {
    if (path.empty()) return;
#ifdef _WIN32
    std::string cmd = "cmd /C start \"\" \"" + path + "\"";
#elif defined(__APPLE__)
    std::string cmd = "open \"" + path + "\"";
#else
    std::string cmd = "xdg-open \"" + path + "\" >/dev/null 2>&1 &";
#endif
    if (std::system(cmd.c_str()) != 0) {
        // Opening a folder is best-effort; the path is still shown in the UI.
    }
}

void start_job(Ui& ui, void (*job)(forge::GuiState&)) {
    if (ui.running.load()) return;
    if (ui.worker.joinable()) ui.worker.join();
    ui.state.source = ui.source;
    ui.state.output = ui.output;
    ui.state.busy = true;
    ui.state.progress = 0.05f;
    ui.running = true;
    ui.worker = std::thread([&ui, job]() {
        job(ui.state);
        ui.state.busy = false;
        ui.running = false;
    });
}

void job_scan(forge::GuiState& s) { forge::gui_scan(s); }
void job_plan(forge::GuiState& s) { forge::gui_plan(s); }
void job_migrate(forge::GuiState& s) { forge::gui_migrate(s); }
void job_validate(forge::GuiState& s) { forge::gui_validate(s); }

void apply_theme() {
    ImGui::StyleColorsLight();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.FrameRounding = 4.0f;
    style.GrabRounding = 4.0f;
    style.WindowPadding = ImVec2(16, 16);
    style.ItemSpacing = ImVec2(10, 8);
    ImVec4* c = style.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.96f, 0.97f, 0.98f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.16f, 0.39f, 0.67f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.20f, 0.47f, 0.78f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.12f, 0.32f, 0.56f, 1.0f);
    c[ImGuiCol_Text] = ImVec4(0.12f, 0.14f, 0.18f, 1.0f);
    c[ImGuiCol_FrameBg] = ImVec4(1, 1, 1, 1);
    c[ImGuiCol_Header] = ImVec4(0.82f, 0.88f, 0.95f, 1);
}

void draw(Ui& ui) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::Begin("Polyglot Forge", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);

    ImGui::TextUnformatted("Polyglot Forge");
    ImGui::SameLine();
    ImGui::TextDisabled("Scan, plan, and migrate without using the command line");
    ImGui::Separator();

    ImGui::TextUnformatted("Source folder");
    ImGui::SetNextItemWidth(-90);
    ImGui::InputText("##source", ui.source, sizeof(ui.source));
    ImGui::SameLine();
    if (ImGui::Button("Browse##src") && !ui.state.busy) {
        auto picked = pick_folder();
        if (!picked.empty()) {
            copy_field(ui.source, sizeof(ui.source), picked);
            if (ui.output[0] == '\0') {
                copy_field(ui.output, sizeof(ui.output), forge::default_gui_output(picked).string());
            }
        }
    }

    ImGui::TextUnformatted("Target stack");
    const auto& targets = forge::gui_targets();
    std::vector<const char*> labels;
    for (const auto& t : targets) labels.push_back(t.label.c_str());
    ImGui::SetNextItemWidth(320);
    ImGui::Combo("##target", &ui.state.target_index, labels.data(), static_cast<int>(labels.size()));
    ImGui::SameLine();
    ImGui::Checkbox("1-to-N", &ui.state.one_to_n);
    ImGui::SameLine();
    ImGui::Checkbox("Use AI", &ui.state.use_ai);

    ImGui::TextUnformatted("Output folder");
    ImGui::SetNextItemWidth(-90);
    ImGui::InputText("##output", ui.output, sizeof(ui.output));
    ImGui::SameLine();
    if (ImGui::Button("Browse##out") && !ui.state.busy) {
        auto picked = pick_folder();
        if (!picked.empty()) copy_field(ui.output, sizeof(ui.output), picked);
    }

    ImGui::BeginDisabled(ui.state.busy);
    if (ImGui::Button("Scan", ImVec2(120, 36))) start_job(ui, job_scan);
    ImGui::SameLine();
    if (ImGui::Button("Plan", ImVec2(120, 36))) start_job(ui, job_plan);
    ImGui::SameLine();
    if (ImGui::Button("Migrate", ImVec2(120, 36))) start_job(ui, job_migrate);
    ImGui::SameLine();
    if (ImGui::Button("Validate", ImVec2(120, 36))) start_job(ui, job_validate);
    ImGui::SameLine();
    if (ImGui::Button("Open Report", ImVec2(140, 36))) {
        auto report = std::filesystem::path(ui.state.last_output.empty() ? ui.output : ui.state.last_output) /
                      "MIGRATION_REPORT.html";
        open_path(report.string());
    }
    ImGui::EndDisabled();

    ImGui::ProgressBar(ui.state.progress, ImVec2(-1, 0));
    ImGui::TextWrapped("%s", ui.state.status.empty() ? "Ready." : ui.state.status.c_str());

    ImGui::BeginChild("log", ImVec2(0, 140), true);
    for (const auto& line : ui.state.log) ImGui::TextUnformatted(line.c_str());
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();

    ImGui::Separator();
    ImGui::Text("Files: %d    LOC: %d    Verified: %d    Needs review: %d",
                ui.state.summary.files, ui.state.summary.loc,
                ui.state.summary.verified, ui.state.summary.needs_review);
    if (!ui.state.summary.languages.empty()) {
        std::string langs = "Languages: ";
        for (std::size_t i = 0; i < ui.state.summary.languages.size(); ++i) {
            if (i) langs += ", ";
            langs += ui.state.summary.languages[i];
        }
        ImGui::TextWrapped("%s", langs.c_str());
    }
    for (const auto& reason : ui.state.summary.reasons) {
        ImGui::BulletText("%s", reason.c_str());
    }
    if (ImGui::Button("Open output folder")) {
        open_path(ui.state.last_output.empty() ? ui.output : ui.state.last_output);
    }
    ImGui::SameLine();
    if (ImGui::Button("Open MIGRATION_REPORT.html")) {
        auto report = std::filesystem::path(ui.state.last_output.empty() ? ui.output : ui.state.last_output) /
                      "MIGRATION_REPORT.html";
        open_path(report.string());
    }

    ImGui::Separator();
    ImGui::TextUnformatted("Free local AI");
    ImGui::TextWrapped("%s", ui.state.model_detail.c_str());
    ImGui::BeginDisabled(ui.state.busy);
    if (ImGui::Button("Download small model")) {
        if (ui.worker.joinable()) ui.worker.join();
        ui.state.busy = true;
        ui.running = true;
        ui.worker = std::thread([&ui]() {
            forge::gui_download_model(ui.state, true);
            ui.state.busy = false;
            ui.running = false;
        });
    }
    ImGui::SameLine();
    if (ImGui::Button("Download standard model")) {
        if (ui.worker.joinable()) ui.worker.join();
        ui.state.busy = true;
        ui.running = true;
        ui.worker = std::thread([&ui]() {
            forge::gui_download_model(ui.state, false);
            ui.state.busy = false;
            ui.running = false;
        });
    }
    ImGui::EndDisabled();
    if (ui.state.busy) ImGui::ProgressBar(ui.state.progress, ImVec2(-1, 0), "Working");

    ImGui::End();
}

bool save_screenshot(const char* path, int width, int height) {
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width * height * 3));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    std::vector<unsigned char> flipped(pixels.size());
    for (int y = 0; y < height; ++y) {
        std::memcpy(flipped.data() + static_cast<std::size_t>(y * width * 3),
                    pixels.data() + static_cast<std::size_t>((height - 1 - y) * width * 3),
                    static_cast<std::size_t>(width * 3));
    }
    return stbi_write_png(path, width, height, 3, flipped.data(), width * 3) != 0;
}

}  // namespace

int forge_gui_main(int argc, char** argv) {
    const auto started = std::chrono::steady_clock::now();
    const char* screenshot = nullptr;
    bool startup_benchmark = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) screenshot = argv[++i];
        if (std::strcmp(argv[i], "--startup-benchmark") == 0) startup_benchmark = true;
    }

    auto write_startup = [](const char* text) {
        FILE* out = std::fopen("forge-startup.txt", "a");
        if (out) {
            std::fprintf(out, "%s\n", text);
            std::fclose(out);
        }
    };
    if (startup_benchmark) std::remove("forge-startup.txt");
    glfwSetErrorCallback([](int code, const char* message) {
        FILE* out = std::fopen("forge-startup.txt", "a");
        if (out) {
            std::fprintf(out, "glfw_error %d %s\n", code, message ? message : "");
            std::fclose(out);
        }
    });
    if (!glfwInit()) {
        write_startup("glfwInit failed");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
    // Keep the benchmark window visible. Hidden windows fail on some Windows runners.
    if (screenshot) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    GLFWwindow* window = glfwCreateWindow(1100, 760, "Polyglot Forge", nullptr, nullptr);
    if (!window) {
        glfwDefaultWindowHints();
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
        if (screenshot) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        window = glfwCreateWindow(1100, 760, "Polyglot Forge", nullptr, nullptr);
    }
    if (!window) {
        glfwDefaultWindowHints();
        if (screenshot) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        window = glfwCreateWindow(1100, 760, "Polyglot Forge", nullptr, nullptr);
    }
    if (!window) {
        write_startup("glfwCreateWindow failed");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    apply_theme();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 150");

    Ui ui;
    ui.state.model_detail = "Checking AI status...";
    forge::gui_log(ui.state, "Choose a source folder, then Scan or Migrate.");

    int frames = 0;
    bool background_started = false;
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        draw(ui);
        ImGui::Render();
        int w = 0, h = 0;
        glfwGetFramebufferSize(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.96f, 0.97f, 0.98f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
        if (!background_started && !startup_benchmark) {
            background_started = true;
            ui.background = std::thread([&ui]() {
                forge::GuiState snapshot;
                forge::gui_refresh_ai(snapshot);
                std::lock_guard<std::mutex> lock(ui.mutex);
                ui.state.model_present = snapshot.model_present;
                ui.state.model_detail = snapshot.model_detail;
            });
        }
        if (startup_benchmark) {
            auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
            std::printf("startup_ms=%.1f\n", ms);
            std::fflush(stdout);
            FILE* out = std::fopen("forge-startup.txt", "a");
            if (out) {
                std::fprintf(out, "startup_ms=%.1f\n", ms);
                std::fclose(out);
            }
            if (ui.worker.joinable()) ui.worker.join();
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplGlfw_Shutdown();
            ImGui::DestroyContext();
            glfwDestroyWindow(window);
            glfwTerminate();
            return ms > 5000.0 ? 1 : 0;
        }
        if (screenshot && ++frames >= 3) {
            bool ok = save_screenshot(screenshot, w, h);
            glfwSetWindowShouldClose(window, GLFW_TRUE);
            if (!ok) {
                ImGui_ImplOpenGL3_Shutdown();
                ImGui_ImplGlfw_Shutdown();
                ImGui::DestroyContext();
                glfwDestroyWindow(window);
                glfwTerminate();
                return 1;
            }
        }
    }

    if (ui.worker.joinable()) ui.worker.join();
    if (ui.background.joinable()) ui.background.join();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
