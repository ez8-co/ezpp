/*
  ezpp -- Easy performance profiler for C++.

  Copyright (c) 2010-2017 <http://ez8.co> <orca.zhang@yahoo.com>

  This library is released under the MIT License.
  Please see LICENSE file or visit https://github.com/ez8-co/ezpp for details.
 */
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <functional>
#include <iomanip>
#include <istream>
#include <locale>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(_WIN32)
  #include <windows.h>
#elif defined(__linux__)
  #if defined(__x86_64__)
    #include <condition_variable>
    #include <emmintrin.h>
  #endif
  #include <sys/syscall.h>
  #include <unistd.h>
#elif defined(__APPLE__)
  #include <pthread.h>
#else
  #include <thread>
#endif

#define EZPP_NODE_MAX                 512

#define EZPP_ADD_OPTION(option)       ::ezpp::inst().addOption(option)
#define EZPP_REMOVE_OPTION(option)    ::ezpp::inst().removeOption(option)
#define EZPP_SET_OUTPUT(file)         ::ezpp::inst().setOutputFileName(file)
#define EZPP_PRINT()                  ::ezpp::inst().print()
#define EZPP_SAVE(file)               ::ezpp::inst().save(file)
#define EZPP_CLEAR()                  ::ezpp::inst().clear()
#define EZPP_ENABLED()                ::ezpp::detail::enabled_flag().load(std::memory_order_relaxed)

#define EZPP_OPT_SAVE_IN_DTOR         0x80

#define EZPP_OPT_SORT_BY_NAME         0x40
#define EZPP_OPT_SORT_BY_CALL         0x20
#define EZPP_OPT_SORT_BY_COST         0x10

#define EZPP_OPT_CALL_TREE            0x08
#define EZPP_OPT_QUIET                0x04

#define EZPP_OPT_FORCE_ENABLE         0x02
#define EZPP_OPT_FORCE_DISABLE        0x01

#define EZPP_OPT_SORT                 (EZPP_OPT_SORT_BY_NAME | EZPP_OPT_SORT_BY_CALL | EZPP_OPT_SORT_BY_COST)
#define EZPP_OPT_SWITCH               (EZPP_OPT_FORCE_ENABLE | EZPP_OPT_FORCE_DISABLE)

//////////////////////////////////////////////////////////////////////////

#define EZPP()                        _EZPP_AUX_BASE(, 0, "")
#define EZPP_IN_LOOP()                _EZPP_AUX_BASE(il_, EZPP_NODE_IN_LOOP, "")
#define EZPP_EX(desc)                 _EZPP_AUX_BASE(ex_, 0, desc)
#define EZPP_EX_IN_LOOP(desc)         _EZPP_AUX_BASE(ex_il_, EZPP_NODE_IN_LOOP, desc)
#define EZPP_DO()                     _EZPP_AUX_BASE(do_, EZPP_NODE_DIRECT_OUTPUT, "")
#define EZPP_EX_DO(desc)              _EZPP_AUX_BASE(ex_do_, EZPP_NODE_DIRECT_OUTPUT, desc)

//////////////////////////////////////////////////////////////////////////

#define EZPP_BEGIN(x)                 _EZPP_NO_AUX_BEGIN_BASE(cc_##x, 0, "")
#define EZPP_END(x)                   _EZPP_NO_AUX_END_BASE(cc_##x)

#define EZPP_BEGIN_EX(x, desc)        _EZPP_NO_AUX_BEGIN_BASE(cc_ex_##x, 0, desc)
#define EZPP_END_EX(x)                _EZPP_NO_AUX_END_BASE(cc_ex_##x)

#define EZPP_BEGIN_DO(x)              _EZPP_NO_AUX_BEGIN_BASE(cc_##x, EZPP_NODE_DIRECT_OUTPUT, "")
#define EZPP_END_DO(x)                _EZPP_NO_AUX_END_BASE(cc_##x)

#define EZPP_BEGIN_EX_DO(x, desc)     _EZPP_NO_AUX_BEGIN_BASE(cc_ex_do_##x, EZPP_NODE_DIRECT_OUTPUT, desc)
#define EZPP_END_EX_DO(x)             _EZPP_NO_AUX_END_BASE(cc_ex_do_##x)

//////////////////////////////////////////////////////////////////////////

#define EZPP_CLS_REGISTER()           _EZPP_CLS_REGISTER_BASE(plain)
#define EZPP_CLS_INIT()               _EZPP_CLS_INIT_BASE(plain, 0, "")

#define EZPP_CLS_REGISTER_EX()        _EZPP_CLS_REGISTER_BASE(ex_)
#define EZPP_CLS_INIT_EX(desc)        _EZPP_CLS_INIT_BASE(ex_, 0, desc)

#define EZPP_CLS_REGISTER_DO()        _EZPP_CLS_REGISTER_BASE(do_)
#define EZPP_CLS_INIT_DO()            _EZPP_CLS_INIT_BASE(do_, EZPP_NODE_DIRECT_OUTPUT, "")

#define EZPP_CLS_REGISTER_EX_DO()     _EZPP_CLS_REGISTER_BASE(ex_do_)
#define EZPP_CLS_INIT_EX_DO(desc)     _EZPP_CLS_INIT_BASE(ex_do_, EZPP_NODE_DIRECT_OUTPUT, desc)

//////////////////////////////////////////////////////////////////////////

#define EZPP_ILDO_DECL(x)             _EZPP_ILDO_DECL_BASE(x, 0, "")
#define EZPP_ILDO_DECL_IL(x)          _EZPP_ILDO_DECL_BASE(x, EZPP_NODE_IN_LOOP, "")
#define EZPP_ILDO(x)                  _EZPP_ILDO_BASE(x)
#define EZPP_ILDO_BEGIN(x)            _EZPP_ILDO_BEGIN_BASE(x)
#define EZPP_ILDO_END(x)              _EZPP_ILDO_END_BASE(x)

#define EZPP_ILDO_EX_DECL(x, desc)    _EZPP_ILDO_DECL_BASE(ex_##x, 0, desc)
#define EZPP_ILDO_EX_DECL_IL(x, desc) _EZPP_ILDO_DECL_BASE(ex_##x, EZPP_NODE_IN_LOOP, desc)
#define EZPP_ILDO_EX(x)               _EZPP_ILDO_BASE(ex_##x)
#define EZPP_ILDO_EX_BEGIN(x)         _EZPP_ILDO_BEGIN_BASE(ex_##x)
#define EZPP_ILDO_EX_END(x)           _EZPP_ILDO_END_BASE(ex_##x)

//////////////////////////////////////////////////////////////////////////

#define EZPP_NODE_IN_LOOP             0x08
#define EZPP_NODE_DIRECT_OUTPUT       0x04
#define EZPP_NODE_AUTO_START          0x02
#define EZPP_NODE_CLS                 0x01

//////////////////////////////////////////////////////////////////////////

#define EZPP_THREAD_ID                (::ezpp::detail::thread_id())
#define EZPP_SAVE_JSON(file)          ::ezpp::inst().save_json(file)
#define EZPP_SAVE_FOLDED(file)        ::ezpp::inst().save_folded(file)

namespace ezpp {
  namespace detail {
    typedef std::int64_t ticks;

    inline std::atomic<bool>& enabled_flag() {
      static std::atomic<bool> value{false};
      return value;
    }

    inline std::atomic<bool>& running_flag() {
      static std::atomic<bool> value{false};
      return value;
    }

    inline ticks now_ns() {
      return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    inline size_t native_thread_id() {
#if defined(_WIN32)
      return GetCurrentThreadId();
#elif defined(__linux__)
      return static_cast<size_t>(syscall(SYS_gettid));
#elif defined(__APPLE__)
      std::uint64_t id = 0;
      pthread_threadid_np(nullptr, &id);
      return static_cast<size_t>(id);
#else
      return std::hash<std::thread::id>()(std::this_thread::get_id());
#endif
    }

    inline size_t thread_id() {
      static thread_local const size_t id = native_thread_id();
      return id;
    }

    struct totals {
      ticks wall = 0;
      ticks start = 0;
      size_t calls = 0;
      size_t active = 0;
      size_t recursive = 0;
      int end_line = 0;
    };

    struct context {
      ticks wall = 0;
      ticks start = 0;
      size_t depth = 0;
    };

#if defined(__linux__) && defined(__x86_64__)
    class site_mutex {
    public:
      void lock() {
        if (try_acquire()) return;
        // ponytail: spin briefly for short site updates, then block if the owner is delayed.
        for (int spin = 0; spin != 32; ++spin) {
          _mm_pause();
          if (state_.load(std::memory_order_relaxed) == unlocked && try_acquire()) return;
        }
        std::unique_lock<std::mutex> lock(wait_mutex_);
        while (state_.exchange(contended, std::memory_order_acquire) != unlocked)
          ready_.wait(lock);
      }

      void unlock() noexcept {
        if (state_.exchange(unlocked, std::memory_order_release) != contended) return;
        // Hold the wait mutex so a waiter cannot miss the wake before it sleeps.
        std::lock_guard<std::mutex> lock(wait_mutex_);
        ready_.notify_one();
      }

    private:
      enum { unlocked, locked, contended };
      std::atomic<int> state_{unlocked};
      std::mutex wait_mutex_;
      std::condition_variable ready_;

      bool try_acquire() {
        int expected = unlocked;
        return state_.compare_exchange_strong(expected, locked, std::memory_order_acquire);
      }
    };
#else
    using site_mutex = std::mutex;
#endif

    struct site {
      const size_t id;
      const unsigned char flags;
      const std::string file;
      const int line;
      const std::string name;
      std::string desc;
      site_mutex mutex;
      size_t generation = 0;
      size_t holds = 0;
      totals stats;
      size_t first_id = 0;
      context first;
      std::unordered_map<size_t, context> others;

      site(size_t id, unsigned char flags, const char* file, int line, const char* name)
        : id(id), flags(flags), file(file), line(line), name(name) {}

      void reset() {
        stats = totals();
        holds = 0;
        first = context();
        others.clear();
      }

      context& for_context(size_t id) {
        if (!stats.calls) first_id = id;
        return first_id == id ? first : others[id];
      }

      bool direct() const { return (flags & EZPP_NODE_DIRECT_OUTPUT) != 0; }
      bool is_class() const { return (flags & EZPP_NODE_CLS) != 0; }
    };

    struct row {
      const site* source;
      totals stats;
      ticks open;
      std::string desc;
      std::vector<std::pair<size_t, ticks> > contexts;

      row(const site& source, ticks now, bool include_contexts)
        : source(&source), stats(source.stats), open(stats.active ? now - stats.start : 0),
          desc(source.desc) {
        if (include_contexts && stats.calls) {
          contexts.emplace_back(source.first_id, source.first.wall);
          for (const auto& entry : source.others)
            contexts.emplace_back(entry.first, entry.second.wall);
        }
      }
    };

    struct tree_row {
      size_t parent;
      const site* source;
      std::string desc;
      size_t calls = 0;
      ticks inclusive = 0;
      ticks self = 0;

      tree_row(size_t parent, const site* source) : parent(parent), source(source), desc(source->desc) {}
    };

    struct path_hash {
      size_t operator()(const std::pair<size_t, size_t>& path) const {
        return path.second ^ (path.first + 0x9e3779b9u + (path.second << 6) + (path.second >> 2));
      }
    };

    inline void duration(std::ostream& out, ticks ns) {
      const ticks seconds = ns / 1000000000;
      const ticks hours = seconds / 3600;
      const ticks minutes = seconds / 60 % 60;
      if (hours) out << hours << (hours == 1 ? " hour, " : " hours, ");
      if (minutes) out << minutes << (minutes == 1 ? " min, " : " mins, ");
      const double rest = (ns % 60000000000LL) / 1000000000.0;
      out << std::fixed << std::setprecision(2);
      if (rest < 1) out << rest * 1000 << " ms";
      else out << rest << (rest > 1 ? " secs" : " sec");
    }

    inline double percent(ticks wall, ticks elapsed) {
      return elapsed > 0 ? 100.0 * wall / elapsed : 0.0;
    }

    inline bool hotspot(ticks wall, ticks elapsed) {
      return elapsed > 0 && wall >= elapsed / 5 + (elapsed % 5 != 0);
    }

    inline void text_row(std::ostream& out, const row& value, ticks elapsed) {
      const site& s = *value.source;
      const totals& t = value.stats;
      out << "[Name] " << s.name << " (" << s.file << ':' << s.line;
      if (t.end_line) out << '~' << t.end_line;
      out << ')';
      if (!value.desc.empty()) out << " \"" << value.desc << '"';
      out << "\r\n";
      if (t.active) out << "Warning: unbalance detected! Mismatch or haven't ended yet!\r\n";
      out << "[Time] ";
      duration(out, t.wall);
      if (t.active) {
        out << " (+ ";
        duration(out, value.open);
        out << ')';
      }
      if (elapsed > 0) {
        out << " [" << percent(t.wall, elapsed) << "% of elapsed]";
        if (hotspot(t.wall, elapsed)) out << " [Hotspot]";
      }
      out << "\r\n";
      ticks context_total = 0;
      for (const auto& entry : value.contexts) {
        if (s.is_class()) out << "    (Object : 0x" << std::hex << entry.first << std::dec << ") ";
        else out << "    (Thread ID : " << entry.first << ") ";
        if (value.contexts.size() > 1) duration(out, entry.second);
        out << "\r\n";
        context_total += entry.second;
      }
      if (value.contexts.size() > 1) {
        out << "  [Avg] ";
        duration(out, context_total / static_cast<ticks>(value.contexts.size()));
        out << "\r\n  [Total] ";
        duration(out, context_total);
        out << "\r\n";
      }
      if (t.recursive) out << "[Recursive calls] " << t.recursive << "\r\n";
      out << "[Call] " << t.calls << "\r\n\r\n";
    }

    inline bool write_file(const std::string& file, const std::string& data) {
      if (file.empty() || file.find('\0') != std::string::npos) return false;
#ifdef _MSC_VER
      FILE* fp = nullptr;
      if (::fopen_s(&fp, file.c_str(), "wb") != 0) return false;
#else
      FILE* fp = std::fopen(file.c_str(), "wb");
      if (!fp) return false;
#endif
      const bool written = std::fwrite(data.data(), 1, data.size(), fp) == data.size();
      return std::fclose(fp) == 0 && written;
    }

    inline void print_text(const std::string& data) {
      if (!data.empty()) std::fwrite(data.data(), 1, data.size(), stdout);
    }

    inline size_t utf8_width(const std::string& value, size_t i) {
      const unsigned char lead = value[i];
      const size_t width = lead < 0xc2 ? 0 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : lead < 0xf5 ? 4 : 0;
      if (!width || width > value.size() - i) return 0;
      const unsigned char second = value[i + 1];
      if ((lead == 0xe0 && second < 0xa0) || (lead == 0xed && second >= 0xa0) ||
          (lead == 0xf0 && second < 0x90) || (lead == 0xf4 && second >= 0x90)) return 0;
      for (size_t j = 1; j < width; ++j)
        if ((static_cast<unsigned char>(value[i + j]) & 0xc0) != 0x80) return 0;
      return width;
    }

    inline void json_string(std::ostream& out, const std::string& value) {
      const char hex[] = "0123456789abcdef";
      out.put('"');
      for (size_t i = 0; i < value.size(); ++i) {
        const unsigned char c = value[i];
        if (c == '"' || c == '\\') {
          out.put('\\').put(static_cast<char>(c));
        } else if (c >= 0x20 && c < 0x80) {
          out.put(static_cast<char>(c));
        } else if (const size_t width = c >= 0x80 ? utf8_width(value, i) : 0) {
          out.write(value.data() + i, width);
          i += width - 1;
        } else {
          out << "\\u00" << hex[c >> 4] << hex[c & 15];
        }
      }
      out.put('"');
    }

    inline void json_site(std::ostream& out, const site& s, const std::string& desc) {
      out << "\"site_id\":" << s.id << ",\"name\":";
      json_string(out, s.name);
      out << ",\"file\":";
      json_string(out, s.file);
      out << ",\"line\":" << s.line << ",\"description\":";
      json_string(out, desc);
    }

    inline void folded_label(std::ostream& out, const site& s) {
      const std::string value = s.name + " (" + s.file + ':' + std::to_string(s.line) + ')';
      const char hex[] = "0123456789abcdef";
      for (const unsigned char c : value) {
        if (c == ';' || c == '%' || c < 0x20 || c == 0x7f)
          out << '%' << hex[c >> 4] << hex[c & 15];
        else out.put(static_cast<char>(c));
      }
    }

    class scope;
  }

  inline std::int64_t time_now() { return detail::now_ns() / 1000000; }

  // Give each coroutine its own context and serialize its resume/destroy calls.
  class coroutine_context {
  public:
    coroutine_context() = default;
    coroutine_context(const coroutine_context&) = delete;
    coroutine_context& operator=(const coroutine_context&) = delete;

    template<class Handle>
    void resume(Handle handle) {
      binding attached(*this);
      handle.resume();
    }

    template<class Handle>
    void destroy(Handle handle) {
      binding attached(*this);
      handle.destroy();
    }

  private:
    friend class detail::scope;

    static coroutine_context*& current() {
      static thread_local coroutine_context* context = nullptr;
      return context;
    }

    struct binding {
      coroutine_context* previous = current();
      explicit binding(coroutine_context& context) { current() = &context; }
      ~binding() { current() = previous; }
    };

    detail::scope* trace_ = nullptr;
    detail::scope* active_ = nullptr;
  };

  class ezpp {
  public:
    bool enabled() const { return EZPP_ENABLED(); }

    void addOption(unsigned char option) {
      std::lock_guard<std::mutex> lock(mutex_);
      if (option & EZPP_OPT_SORT) options_ &= ~EZPP_OPT_SORT;
      options_ |= option & (EZPP_OPT_SORT | EZPP_OPT_SAVE_IN_DTOR | EZPP_OPT_QUIET);
      if (option & EZPP_OPT_CALL_TREE) tracing_.store(true, std::memory_order_relaxed);
      if (option & EZPP_OPT_FORCE_ENABLE) set_enabled(true);
      if (option & EZPP_OPT_FORCE_DISABLE) set_enabled(false);
    }

    void removeOption(unsigned char option) {
      std::lock_guard<std::mutex> lock(mutex_);
      options_ &= ~option;
      if (option & EZPP_OPT_CALL_TREE) tracing_.store(false, std::memory_order_relaxed);
      if ((option & EZPP_OPT_FORCE_DISABLE) && !enabled()) set_enabled(true);
      if ((option & EZPP_OPT_FORCE_ENABLE) && enabled()) set_enabled(false);
    }

    void setOutputFileName(const std::string& file) {
      std::lock_guard<std::mutex> lock(mutex_);
      file_ = file;
    }

    std::string getOutputFileName() {
      std::lock_guard<std::mutex> lock(mutex_);
      return file_.empty() ? "ezpp.log" : file_;
    }

    void clear() {
      std::lock_guard<std::mutex> lock(mutex_);
      begin_ = detail::now_ns();
      tree_.clear();
      paths_.clear();
      dropped_ = 0;
      const size_t generation = generation_.fetch_add(1, std::memory_order_relaxed) + 1;
      for (const auto& s : sites_) {
        std::lock_guard<detail::site_mutex> site_lock(s->mutex);
        if (s->generation != generation) {
          s->reset();
          s->generation = generation;
        }
      }
    }

    void print() { detail::print_text(text_report()); }

    void save(const std::string& file = "") {
      detail::write_file(file.empty() ? getOutputFileName() : file, text_report());
    }

    std::string snapshot_json() {
      const snapshot data = collect(false, true);
      std::ostringstream out;
      out.imbue(std::locale::classic());
      out << "{\"schema_version\":1,\"elapsed_ns\":" << data.elapsed << ",\"sites\":[";
      bool comma = false;
      for (const auto& row : data.rows) {
        if (comma) out << ',';
        comma = true;
        out << '{';
        detail::json_site(out, *row.source, row.desc);
        out << ",\"end_line\":" << row.stats.end_line
            << ",\"calls\":" << row.stats.calls << ",\"active_calls\":" << row.stats.active
            << ",\"recursive_calls\":" << row.stats.recursive << ",\"wall_ns\":" << row.stats.wall
            << ",\"active_wall_ns\":" << row.open << ",\"wall_percent\":" << std::fixed
            << std::setprecision(4) << detail::percent(row.stats.wall, data.elapsed)
            << ",\"hotspot\":" << (detail::hotspot(row.stats.wall, data.elapsed) ? "true" : "false") << '}';
      }
      detail::ticks captured = 0;
      for (const auto& row : data.tree) captured += row.self;
      out << "],\"call_tree\":{\"enabled\":" << (data.tracing ? "true" : "false")
          << ",\"captured_ns\":" << captured
          << ",\"dropped_calls\":" << data.dropped << ",\"nodes\":[";
      for (size_t i = 0; i < data.tree.size(); ++i) {
        if (i) out << ',';
        const auto& row = data.tree[i];
        out << "{\"id\":" << i + 1 << ",\"parent_id\":" << row.parent << ',';
        detail::json_site(out, *row.source, row.desc);
        out << ",\"calls\":" << row.calls << ",\"inclusive_ns\":" << row.inclusive
            << ",\"self_ns\":" << row.self << ",\"hint\":";
        if (!data.dropped && detail::hotspot(row.inclusive, captured)) {
          const bool mostly_self = row.self >= row.inclusive - row.self;
          out << (mostly_self ? "\"split_scope\"" : "\"inspect_children\"");
        } else {
          out << "null";
        }
        out << '}';
      }
      out << "]}}\n";
      return out.str();
    }

    std::string folded_stacks() {
      const snapshot data = collect(false, true);
      std::ostringstream out;
      out.imbue(std::locale::classic());
      std::vector<const detail::site*> path;
      for (size_t i = 0; i < data.tree.size(); ++i) {
        const auto& row = data.tree[i];
        if (!row.self) continue;
        path.clear();
        for (size_t id = i + 1; id; id = data.tree[id - 1].parent)
          path.push_back(data.tree[id - 1].source);
        for (auto it = path.rbegin(); it != path.rend(); ++it) {
          if (it != path.rbegin()) out << ';';
          detail::folded_label(out, **it);
        }
        out << ' ' << row.self << '\n';
      }
      return out.str();
    }

    bool save_json(const std::string& file) {
      return detail::write_file(file, snapshot_json());
    }

    bool save_folded(const std::string& file) {
      return detail::write_file(file, folded_stacks());
    }

  private:
    friend class detail::scope;
    friend ezpp& inst();

    struct snapshot {
      std::vector<detail::row> rows;
      std::vector<detail::tree_row> tree;
      detail::ticks elapsed = 0;
      size_t dropped = 0;
      bool tracing = false;
      unsigned char options = 0;
    };

    std::mutex mutex_;
    std::vector<std::unique_ptr<detail::site> > sites_;
    std::unordered_map<std::pair<size_t, size_t>, size_t, detail::path_hash> paths_;
    std::vector<detail::tree_row> tree_;
    std::atomic<size_t> generation_{1};
    std::atomic<bool> tracing_{false};
    size_t dropped_ = 0;
    detail::ticks begin_ = 0;
    unsigned char options_ = 0;
    std::string file_;

    ezpp() { detail::running_flag().store(true, std::memory_order_relaxed); }
    ~ezpp() {
      detail::running_flag().store(false, std::memory_order_relaxed);
      const bool save_at_exit = detail::enabled_flag().exchange(false, std::memory_order_relaxed)
        && (options_ & EZPP_OPT_SAVE_IN_DTOR);
      if ((options_ & EZPP_OPT_QUIET) && !save_at_exit) return;
      try {
        const std::string report = text_report();
        if (!(options_ & EZPP_OPT_QUIET)) detail::print_text(report);
        if (save_at_exit) detail::write_file(getOutputFileName(), report);
      } catch (...) {} // Reporting during shutdown cannot propagate exceptions.
    }

    void set_enabled(bool value) {
      if (value && !begin_) begin_ = detail::now_ns();
      detail::enabled_flag().store(value, std::memory_order_relaxed);
    }

    detail::site* register_site(std::atomic<detail::site*>& cache, unsigned char flags,
                                const char* file, int line, const char* name) {
      std::lock_guard<std::mutex> lock(mutex_);
      if (auto* s = cache.load(std::memory_order_relaxed)) return s;
      std::unique_ptr<detail::site> created(new detail::site(sites_.size() + 1, flags, file, line, name));
      auto* s = created.get();
      sites_.push_back(std::move(created));
      cache.store(s, std::memory_order_release);
      return s;
    }

    snapshot collect(bool contexts, bool call_tree) {
      std::lock_guard<std::mutex> lock(mutex_);
      snapshot data;
      const size_t generation = generation_.load(std::memory_order_relaxed);
      for (const auto& s : sites_) {
        if (s->direct()) continue;
        std::lock_guard<detail::site_mutex> site_lock(s->mutex);
        if (s->generation == generation && s->stats.calls)
          data.rows.emplace_back(*s, s->stats.active ? detail::now_ns() : 0, contexts);
      }
      if (begin_) data.elapsed = detail::now_ns() - begin_;
      data.options = options_;
      if (call_tree) {
        data.tree = tree_;
        data.tracing = tracing_.load(std::memory_order_relaxed);
        data.dropped = dropped_;
      }
      return data;
    }

    std::string text_report() {
      snapshot data = collect(true, false);
      if (data.rows.empty()) return "";
      std::ostringstream out;
      out.imbue(std::locale::classic());
      out << "========== Easy Performance Profiler Report ==========\r\n";
      const auto section = [&](const char* name) {
        out << "\r\n     [Sort By " << name << "]\r\n\r\n";
        size_t number = 0;
        for (const auto& row : data.rows) {
          out << "No." << ++number << "\r\n";
          detail::text_row(out, row, data.elapsed);
        }
      };
      if ((data.options & EZPP_OPT_SORT_BY_NAME) || !(data.options & EZPP_OPT_SORT)) {
        std::sort(data.rows.begin(), data.rows.end(), [](const detail::row& a, const detail::row& b) {
          return a.source->name < b.source->name;
        });
        section("Name");
      }
      if (data.options & EZPP_OPT_SORT_BY_CALL) {
        std::sort(data.rows.begin(), data.rows.end(), [](const detail::row& a, const detail::row& b) {
          return a.stats.calls < b.stats.calls;
        });
        section("Call");
      }
      if (data.options & EZPP_OPT_SORT_BY_COST) {
        std::sort(data.rows.begin(), data.rows.end(), [](const detail::row& a, const detail::row& b) {
          return a.stats.wall < b.stats.wall;
        });
        section("Cost");
      }
      out << "====== [Total Time Elapsed] ";
      detail::duration(out, data.elapsed);
      out << " ======\r\n";
      const std::time_t timestamp = std::time(nullptr);
      std::tm date{};
#if defined(_WIN32)
      if (::localtime_s(&date, &timestamp) == 0)
#else
      if (::localtime_r(&timestamp, &date))
#endif
      {
        char date_text[64];
        if (std::strftime(date_text, sizeof(date_text), "%Y-%m-%d %H:%M:%S", &date))
          out << "====== [Generate Date] " << date_text << " ======\r\n";
      }
      return out.str();
    }
  };

  inline ezpp& inst() {
    static ezpp profiler;
    return profiler;
  }

  namespace detail {
    inline void live_reply(std::string request, std::ostream& reply) {
      if (!request.empty() && request.back() == '\r') request.pop_back();
      if (request == "json") reply << "ok\n" << inst().snapshot_json();
      else if (request == "folded") reply << "ok\n" << inst().folded_stacks();
      else reply << "error\n";
      reply << '\n';
    }
  }

  // One request per line. Replies begin with a status line and end with a blank line.
  inline bool serve_live(std::istream& requests, std::ostream& replies) {
    char command[16];
    while (requests.getline(command, sizeof command)) {
      detail::live_reply(std::string(command, static_cast<size_t>(requests.gcount() - !requests.eof())), replies);
      replies << std::flush;
      if (!replies) return false;
    }
    return requests.eof() && !requests.bad();
  }

  namespace detail {
    class scope {
    public:
      scope() = default;
      scope(const scope&) {} // A copied object does not inherit the original timer.
      scope& operator=(const scope&) { return *this; }
      ~scope() {
        if (site_) end();
      }

      template<class Description>
      void start(std::atomic<site*>& cache, unsigned char flags, const char* file, int line,
                 const char* name, const Description& desc, size_t context_id, bool hold = false) {
        ezpp& profiler = inst();
        site* s = cache.load(std::memory_order_acquire);
        if (!s) s = profiler.register_site(cache, flags, file, line, name);
        enter(profiler, *s, context_id, 0, hold, &desc);
      }

      void start_from(const scope& hold) {
        if (hold.site_)
          enter(inst(), *hold.site_, hold.context_id_, hold.generation_, false,
                static_cast<const std::string*>(nullptr));
      }

      bool active() const { return site_ != nullptr; }

      void end(int line = 0) {
        if (!site_ || !running_flag().load(std::memory_order_relaxed)) return;
        ezpp& profiler = inst();
        std::unique_lock<site_mutex> lock(site_->mutex);
        ticks now = 0;
        if (generation_ == profiler.generation_.load(std::memory_order_relaxed)) {
          if (hold_) {
            --site_->holds;
          } else {
            // Nested flat scopes leave both the context and the site active.
            if (linked_ || context_->depth == 1) now = now_ns();
            if (!--context_->depth) context_->wall += now - context_->start;
            if (!--site_->stats.active) site_->stats.wall += now - site_->stats.start;
            if (line) site_->stats.end_line = line;
          }
          if (site_->direct() && !site_->stats.active && !site_->holds && site_->stats.calls)
            emit_direct(lock);
        }
        if (lock.owns_lock()) lock.unlock();
        if (linked_) close_trace(profiler, now);
        if (coroutine_) {
          auto** link = &coroutine_->active_;
          while (*link != this) link = &(*link)->coroutine_parent_;
          *link = coroutine_parent_;
        }
        site_ = nullptr;
      }

    private:
      site* site_ = nullptr;
      context* context_;
      size_t context_id_;
      size_t generation_;
      bool hold_;
      bool linked_;
      size_t path_;
      size_t depth_;
      ticks start_;
      ticks children_;
      scope* parent_;
      coroutine_context* coroutine_;
      scope* coroutine_parent_;

      void emit_direct(std::unique_lock<site_mutex>& lock) noexcept {
        try {
          const row report(*site_, 0, true);
          site_->reset();
          lock.unlock();
          std::ostringstream out;
          out.imbue(std::locale::classic());
          text_row(out, report, 0);
          print_text(out.str());
        } catch (...) {
          if (lock.owns_lock()) site_->reset();
        }
      }

      scope*& top() {
        static thread_local scope* frame = nullptr;
        return coroutine_ ? coroutine_->trace_ : frame;
      }

      bool link_coroutine(bool site_active) {
        coroutine_parent_ = coroutine_->active_;
        coroutine_->active_ = this;
        if (!site_active) return false;
        // ponytail: scan the live stack for recursion. Index it by site if deep stacks dominate.
        for (auto* frame = coroutine_parent_; frame; frame = frame->coroutine_parent_) {
          if (frame->generation_ == generation_ && frame->site_ == site_) return true;
        }
        return false;
      }

      template<class Description>
      void enter(ezpp& profiler, site& s, size_t id, size_t expected, bool hold, const Description* desc) {
        if (site_) end();
        std::unique_lock<site_mutex> lock(s.mutex);
        const size_t generation = profiler.generation_.load(std::memory_order_relaxed);
        if (expected && expected != generation) return;
        if (s.generation != generation) {
          s.reset();
          s.generation = generation;
        }
        if (desc && !s.stats.calls && !s.holds) s.desc = *desc;
        context_ = hold ? nullptr : &s.for_context(id);
        site_ = &s;
        context_id_ = id;
        generation_ = generation;
        hold_ = hold;
        linked_ = false;
        coroutine_ = nullptr;
        if (hold) {
          ++s.holds;
          return;
        }
        const bool function_scope = !s.is_class();
        if (function_scope) coroutine_ = coroutine_context::current();
        const bool recursive = function_scope &&
          (coroutine_ ? link_coroutine(s.stats.active != 0) : context_->depth != 0);
        const bool tracing = function_scope && profiler.tracing_.load(std::memory_order_relaxed);
        const ticks now = tracing || !context_->depth ? now_ns() : 0;
        if (!context_->depth++) context_->start = now;
        if (recursive) ++s.stats.recursive;
        if (!s.stats.active++) s.stats.start = now;
        ++s.stats.calls;
        lock.unlock();
        if (tracing) open_trace(profiler, now);
      }

      void open_trace(ezpp& profiler, ticks now) {
        std::lock_guard<std::mutex> lock(profiler.mutex_);
        if (generation_ != profiler.generation_.load(std::memory_order_relaxed)) return;
        parent_ = top();
        scope* ancestor = parent_ && parent_->generation_ == generation_ ? parent_ : nullptr;
        depth_ = ancestor ? ancestor->depth_ + 1 : 1;
        children_ = 0;
        start_ = now;
        path_ = 0;
        // ponytail: bound memory and stack export work, expose dropped calls for tuning.
        const size_t max_paths = 4096;
        const size_t max_depth = 128;
        if (depth_ <= max_depth && (!ancestor || ancestor->path_)) {
          const size_t parent_path = ancestor ? ancestor->path_ : 0;
          const auto key = std::make_pair(parent_path, site_->id);
          const auto found = profiler.paths_.find(key);
          if (found != profiler.paths_.end()) {
            path_ = found->second;
          } else if (profiler.tree_.size() < max_paths) {
            const size_t id = profiler.tree_.size() + 1;
            const auto added = profiler.paths_.emplace(key, id);
            try {
              profiler.tree_.emplace_back(parent_path, site_);
            } catch (...) {
              profiler.paths_.erase(added.first);
              throw;
            }
            path_ = id;
          }
        }
        if (!path_) ++profiler.dropped_;
        top() = this;
        linked_ = true;
      }

      void close_trace(ezpp& profiler, ticks now) {
        linked_ = false;
        if (top() != this) {
          std::lock_guard<std::mutex> lock(profiler.mutex_);
          const size_t generation = profiler.generation_.load(std::memory_order_relaxed);
          for (scope* current = top(); current; current = current->parent_) {
            if (generation_ == generation && current->generation_ == generation && current->path_) {
              current->path_ = 0;
              ++profiler.dropped_;
            }
            if (current->parent_ == this) {
              current->parent_ = parent_;
              break;
            }
          }
          if (path_ && generation_ == generation) ++profiler.dropped_;
          return;
        }
        top() = parent_;
        if (!path_) return;
        std::lock_guard<std::mutex> lock(profiler.mutex_);
        if (generation_ != profiler.generation_.load(std::memory_order_relaxed)) return;
        const ticks elapsed = now - start_;
        auto& row = profiler.tree_[path_ - 1];
        ++row.calls;
        row.inclusive += elapsed;
        row.self += (std::max)(ticks(0), elapsed - children_);
        if (parent_ && parent_->generation_ == generation_) parent_->children_ += elapsed;
      }
    };
  }
}

#define _EZPP_START(timer, flags, desc, name, context, hold) \
  if (EZPP_ENABLED()) { \
    static std::atomic<::ezpp::detail::site*> ezpp_site{nullptr}; \
    (timer).start(ezpp_site, flags, __FILE__, __LINE__, name, desc, context, hold); \
  }

#define _EZPP_AUX_BASE(sign, flags, desc) \
  ::ezpp::detail::scope _ezpp_a_##sign; \
  _EZPP_START(_ezpp_a_##sign, flags, desc, __FUNCTION__, EZPP_THREAD_ID, false)

#define _EZPP_NO_AUX_BEGIN_BASE(sign, flags, desc) \
  ::ezpp::detail::scope _ezpp_na_##sign; \
  _EZPP_START(_ezpp_na_##sign, flags, desc, __FUNCTION__, EZPP_THREAD_ID, false)

#define _EZPP_NO_AUX_END_BASE(sign) _ezpp_na_##sign.end(__LINE__)

#define _EZPP_CLS_REGISTER_BASE(sign) \
  protected: \
    ::ezpp::detail::scope _ezpp_cls_##sign; \
  public:

#define _EZPP_CLS_INIT_BASE(sign, flags, desc) \
  _EZPP_START(_ezpp_cls_##sign, EZPP_NODE_CLS | flags, desc, typeid(*this).name(), \
              reinterpret_cast<size_t>(this), false)

#define _EZPP_ILDO_DECL_BASE(sign, flags, desc) \
  ::ezpp::detail::scope _ezpp_hold_##sign, _ezpp_manual_##sign; \
  _EZPP_START(_ezpp_hold_##sign, EZPP_NODE_DIRECT_OUTPUT | flags, desc, __FUNCTION__, EZPP_THREAD_ID, true)

#define _EZPP_ILDO_BASE(sign) \
  ::ezpp::detail::scope _ezpp_ildo_##sign; \
  _ezpp_ildo_##sign.start_from(_ezpp_hold_##sign)

#define _EZPP_ILDO_BEGIN_BASE(sign) _ezpp_manual_##sign.start_from(_ezpp_hold_##sign)

#define _EZPP_ILDO_END_BASE(sign) \
  do { \
    if (_ezpp_manual_##sign.active()) _ezpp_manual_##sign.end(); \
    else _ezpp_hold_##sign.end(); \
  } while (false)
