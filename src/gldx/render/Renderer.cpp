module;

#include "gldx/gmf.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

module gldx;

namespace gldx {

void Renderer::Init() {
    RenderContext::AssertRenderThread("Renderer::Init");
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
}

void Renderer::AddPass(std::unique_ptr<RenderPass> pass) {
    passes_.push_back(std::move(pass));
}

void Renderer::BuildPbrPipeline() {
    passes_.clear();
    passes_.push_back(std::make_unique<ShadowPass>());
    passes_.push_back(std::make_unique<GeometryPass>());
    passes_.push_back(std::make_unique<SkyboxPass>());
    passes_.push_back(std::make_unique<PostProcessPass>());
    passes_.push_back(std::make_unique<DebugHudPass>());
}

void Renderer::BuildMinimalPipeline() {
    passes_.clear();
    passes_.push_back(std::make_unique<GeometryPass>());
    passes_.push_back(std::make_unique<DebugHudPass>());
}

void Renderer::Render(RenderFrame& frame) {
    RenderContext::AssertRenderThread("Renderer::Render");
    static const bool profile = std::getenv("GLDX_PROFILE") != nullptr;
    if (!profile) {
        for (auto& pass : passes_) pass->Execute(frame);
        return;
    }

    static std::vector<std::pair<std::string, double>> timings;
    static int frameCount = 0;
    if (timings.empty()) {
        for (const auto& pass : passes_) timings.emplace_back(pass->name(), 0.0);
    }
    for (std::size_t i = 0; i < passes_.size(); ++i) {
        glFinish();
        const auto begin = std::chrono::steady_clock::now();
        passes_[i]->Execute(frame);
        glFinish();
        timings[i].second += std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - begin).count();
    }
    if (++frameCount == 120) {
        for (const auto& [name, ms] : timings)
            std::fprintf(stderr, "[profile] pass %-24s %.2f ms\n", name.c_str(), ms / frameCount);
        frameCount = 0;
        for (auto& entry : timings) entry.second = 0.0;
    }
}

} // namespace gldx
