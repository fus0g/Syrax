// SPDX-License-Identifier: MIT
// compiler - implementation of module syrax.compiler.
module;
#include <unistd.h>
#include <climits>
module syrax.compiler;
import std;
import darksister.process;
import darksister.util;

namespace fs = std::filesystem;

namespace syrax {

namespace {
fs::path exeDir() {
    char buf[PATH_MAX];
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return fs::current_path();
    return fs::path(std::string(buf, static_cast<std::size_t>(n))).parent_path();
}

// The engine is XeTeX. A document written for pdfLaTeX that asks for Times, Helvetica and the like without choosing the T1
// encoding gets plain Latin Modern instead, silently: no bold, no italic. Returns the line of \documentclass then, else 0.
int lostFonts(const std::string& log, const std::string& tex) {
    const auto text = darksister::readFile(log);
    if (!text || text->find("Font shape `TU/p") == std::string::npos) return 0;   // p..: the PostScript families
    std::ifstream in(tex);
    int line = 0, at = 1;
    for (std::string l; std::getline(in, l);) {
        ++line;
        const std::string code = l.substr(0, l.find('%'));
        if (code.find("{fontenc}") != std::string::npos || code.find("{fontspec}") != std::string::npos) return 0;   // chosen already
        if (code.find("\\documentclass") != std::string::npos) at = line;
    }
    return at;
}
}  // namespace

std::string Compiler::findEngine() {
    const fs::path d = exeDir();
    for (const fs::path& c : {d / "bin" / "tectonic", d / "tectonic", d.parent_path() / "bin" / "tectonic"}) {
        std::error_code ec;
        if (fs::is_regular_file(c, ec) && ::access(c.c_str(), X_OK) == 0) return c.string();
    }
    return darksister::findExecutable("tectonic").value_or(std::string());
}

std::string Compiler::findCacheDir() {
    const fs::path d = exeDir();
    for (const fs::path& c : {d / "bundle" / "cache", d / "resources" / "bundle" / "cache", d.parent_path() / "resources" / "bundle" / "cache"}) {
        std::error_code ec;
        if (fs::is_directory(c, ec)) return c.lexically_normal().string();
    }
    return {};
}

bool Compiler::start(const std::string& texFile, const std::string& name) {
    cancel();
    tex_ = texFile;
    outDir_ = fs::path(texFile).parent_path().string();
    name_ = name.empty() ? fs::path(texFile).stem().string() : name;
    log_.clear();
    error_.clear();
    const std::string engine = findEngine();
    if (engine.empty()) { error_ = "The Tectonic TeX engine was not found. Open Tools > Check Tools... to download it."; return false; }
    std::error_code ec;
    fs::create_directories(outDir_, ec);
    hadLog_ = fs::exists((fs::path(outDir_) / fs::path(tex_).stem()).string() + ".log", ec);
    darksister::ProcessOptions o;
    o.argv = {engine, "-Z", "continue-on-errors", "--synctex", "--keep-intermediates", "--keep-logs", "--outdir", outDir_, texFile};
    o.cwd = fs::path(texFile).parent_path().string();
    o.mergeStderr = true;
    o.niceLevel = 0;
    if (const std::string cache = findCacheDir(); !cache.empty()) o.env.emplace_back("TECTONIC_CACHE_DIR", cache);
    auto p = std::make_unique<darksister::Process>();
    if (auto r = p->start(o); !r) { error_ = r.error(); return false; }
    proc_ = std::move(p);
    t0_ = std::chrono::steady_clock::now();
    return true;
}

void Compiler::cancel() {
    if (proc_) { proc_->terminate(true); proc_.reset(); }
}

std::optional<CompileResult> Compiler::poll() {
    if (!proc_) {
        if (error_.empty()) return std::nullopt;
        CompileResult r;
        r.error = std::exchange(error_, {});
        return r;
    }
    std::string chunk;
    long n;
    while ((n = proc_->read(chunk)) > 0) { log_ += chunk; chunk.clear(); }
    if (n < 0) return std::nullopt;   // still running
    const auto code = proc_->tryWait();
    if (!code) return std::nullopt;
    CompileResult r;
    r.log = log_;
    r.ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0_).count();
    std::error_code ec;
    fs::path base = fs::path(outDir_) / fs::path(tex_).stem();
    if (const fs::path wanted = fs::path(outDir_) / name_; wanted != base) {   // the engine names its output after the .tex file
        for (const char* sfx : {".pdf", ".synctex.gz", ".synctex"})
            if (fs::exists(base.string() + sfx, ec)) fs::rename(base.string() + sfx, wanted.string() + sfx, ec);
        base = wanted;
    }
    if (fs::exists(base.string() + ".pdf", ec)) r.pdf = base.string() + ".pdf";
    if (fs::exists(base.string() + ".synctex.gz", ec)) r.synctex = base.string() + ".synctex.gz";
    else if (fs::exists(base.string() + ".synctex", ec)) r.synctex = base.string() + ".synctex";
    r.success = *code == 0 && !r.pdf.empty();
    const std::string logFile = (fs::path(outDir_) / fs::path(tex_).stem()).string() + ".log";
    r.fontsLostAt = lostFonts(logFile, tex_);
    if (!hadLog_) fs::remove(logFile, ec);   // --keep-logs is only for that check; the project folder gets no new file
    proc_.reset();
    return r;
}

}  // namespace syrax
