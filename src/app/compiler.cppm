// SPDX-License-Identifier: MIT
// syrax.compiler - runs the Tectonic TeX engine on a document in the background and reports what came out.
export module syrax.compiler;
import std;
import darksister.process;

export namespace syrax {

struct CompileResult {
    bool success = false;
    std::string pdf, synctex;   // paths of the files written (empty when absent)
    std::string log;            // everything the engine printed
    long long ms = 0;
    std::string error;          // the engine could not be run at all
    int fontsLostAt = 0;        // bold and italic were lost (a pdfLaTeX document): the line of \documentclass, else 0
};

class Compiler {
public:
    // The tectonic binary: next to the program (bin/tectonic), beside it, or on PATH. Empty when there is none.
    static std::string findEngine();
    // Where the offline TeX bundle lives when one ships with the program (bundle/cache next to it); empty to use Tectonic's own cache.
    static std::string findCacheDir();

    bool running() const { return proc_ != nullptr; }
    // Starts compiling `texFile`, writing into its folder. The PDF and SyncTeX file are named `name` (default: the file's stem).
    // A run in progress is cancelled first.
    bool start(const std::string& texFile, const std::string& name = {});
    void cancel();
    // File descriptor to watch for output while running (-1 when idle).
    int fd() const { return proc_ ? proc_->outFd() : -1; }
    // Collects output; returns the result once the run has finished.
    std::optional<CompileResult> poll();
    const std::string& liveLog() const { return log_; }
    const std::string& texFile() const { return tex_; }

private:
    std::unique_ptr<darksister::Process> proc_;
    std::string log_, tex_, outDir_, name_, error_;
    bool hadLog_ = false;   // there was a .log next to the source before this run: it is not ours to delete
    std::chrono::steady_clock::time_point t0_;
};

}  // namespace syrax
