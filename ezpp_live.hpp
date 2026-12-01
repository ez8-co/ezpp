#pragma once

#include "ezpp.hpp"

#ifdef _WIN32
  #ifdef _MSC_VER
    #pragma comment(lib, "advapi32.lib")
  #endif
#else
  #include <cerrno>
  #include <cstring>
  #include <fcntl.h>
  #include <poll.h>
  #include <sys/socket.h>
  #include <sys/stat.h>
  #include <sys/un.h>
  #include <unistd.h>
#endif

namespace ezpp {
  inline std::string local_endpoint() {
#ifdef _WIN32
    return "\\\\.\\pipe\\ezpp-" + std::to_string(GetCurrentProcessId());
#else
    return "/tmp/ezpp-" + std::to_string(geteuid()) + "-" + std::to_string(getpid()) + ".sock";
#endif
  }

  namespace detail {
    using ipc_clock = std::chrono::steady_clock;
    const auto ipc_timeout = std::chrono::seconds(2);
    const unsigned ipc_poll_ms = 50;

    // ponytail: one client at a time with a deadline; switch to concurrent
    // connections if snapshot readers need to share a busy endpoint.
    template<class Read, class Write>
    inline void local_session(Read read, Write write) {
      auto deadline = ipc_clock::now() + ipc_timeout;
      std::string command;
      char byte;
      while (read(byte, deadline)) {
        if (byte != '\n') {
          if (command.size() == 15) return;
          command.push_back(byte);
          continue;
        }
        std::ostringstream output;
        live_reply(command, output);
        deadline = ipc_clock::now() + ipc_timeout;
        if (!write(output.str(), deadline)) return;
        command.clear();
        deadline = ipc_clock::now() + ipc_timeout;
      }
    }

#ifdef _WIN32
    struct ipc_handle {
      HANDLE value;
      explicit ipc_handle(HANDLE handle) : value(handle) {}
      ~ipc_handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
      ipc_handle(const ipc_handle&) = delete;
      ipc_handle& operator=(const ipc_handle&) = delete;
    };

    inline HANDLE private_pipe(const std::string& endpoint) {
      const std::string prefix = "\\\\.\\pipe\\";
      if (endpoint.compare(0, prefix.size(), prefix) || endpoint.size() == prefix.size() ||
          endpoint.find_first_of("\\/", prefix.size()) != std::string::npos ||
          endpoint.find('\0') != std::string::npos || endpoint.size() > 256)
        return INVALID_HANDLE_VALUE;

      HANDLE raw_token;
      if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &raw_token)) return INVALID_HANDLE_VALUE;
      ipc_handle token(raw_token);
      alignas(TOKEN_USER) unsigned char user_data[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE] = {};
      DWORD length;
      if (!GetTokenInformation(token.value, TokenUser, user_data, sizeof user_data, &length))
        return INVALID_HANDLE_VALUE;
      auto* user = reinterpret_cast<TOKEN_USER*>(user_data);
      alignas(ACL) unsigned char acl_data[sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) + SECURITY_MAX_SID_SIZE] = {};
      auto* acl = reinterpret_cast<ACL*>(acl_data);
      SECURITY_DESCRIPTOR descriptor;
      if (!InitializeAcl(acl, sizeof acl_data, ACL_REVISION) ||
          !AddAccessAllowedAce(acl, ACL_REVISION, GENERIC_READ | GENERIC_WRITE, user->User.Sid) ||
          !InitializeSecurityDescriptor(&descriptor, SECURITY_DESCRIPTOR_REVISION) ||
          !SetSecurityDescriptorDacl(&descriptor, TRUE, acl, FALSE))
        return INVALID_HANDLE_VALUE;
      SECURITY_ATTRIBUTES attributes = {sizeof attributes, &descriptor, FALSE};
      return CreateNamedPipeA(endpoint.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                              PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_REJECT_REMOTE_CLIENTS,
                              1, 65536, 256, 0, &attributes);
    }

    inline bool pipe_wait(HANDLE pipe, OVERLAPPED& operation, DWORD& bytes,
                          const std::atomic<bool>& stop, ipc_clock::time_point deadline) {
      while (!stop.load() && ipc_clock::now() < deadline) {
        const auto result = WaitForSingleObject(operation.hEvent, ipc_poll_ms);
        if (result == WAIT_OBJECT_0) return GetOverlappedResult(pipe, &operation, &bytes, FALSE) != FALSE;
        if (result != WAIT_TIMEOUT) break;
      }
      CancelIoEx(pipe, &operation);
      GetOverlappedResult(pipe, &operation, &bytes, TRUE);
      return false;
    }
#else
    struct ipc_fd {
      int value;
      explicit ipc_fd(int fd) : value(fd) {}
      ~ipc_fd() { if (value >= 0) close(value); }
      ipc_fd(const ipc_fd&) = delete;
      ipc_fd& operator=(const ipc_fd&) = delete;
    };

    struct ipc_socket_path {
      const char* path;
      struct stat identity;
      ~ipc_socket_path() {
        struct stat current;
        if (lstat(path, &current) == 0 && current.st_dev == identity.st_dev &&
            current.st_ino == identity.st_ino && S_ISSOCK(current.st_mode))
          unlink(path);
      }
    };

    inline bool ipc_nonblocking(int fd) {
      const int flags = fcntl(fd, F_GETFL);
      return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0 &&
             fcntl(fd, F_SETFD, FD_CLOEXEC) == 0;
    }

    inline bool ipc_ready(int fd, short events, const std::atomic<bool>& stop, ipc_clock::time_point deadline) {
      while (!stop.load() && ipc_clock::now() < deadline) {
        pollfd entry = {fd, events, 0};
        const int result = poll(&entry, 1, ipc_poll_ms);
        if (result > 0) return (entry.revents & events) != 0;
        if (result < 0 && errno != EINTR) return false;
      }
      return false;
    }

    inline bool ipc_same_user(int fd) {
#if defined(__linux__)
      struct { pid_t pid; uid_t user; gid_t group; } credentials;
      socklen_t size = sizeof credentials;
      return getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &size) == 0 &&
             size == sizeof credentials && credentials.user == geteuid();
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
      uid_t user;
      gid_t group;
      return getpeereid(fd, &user, &group) == 0 && user == geteuid();
#else
      return false;
#endif
    }
#endif
  }

  // Blocks on the local listener. Set stop and join the calling thread before program teardown.
  inline bool serve_local(const std::string& endpoint, const std::atomic<bool>& stop) {
    using namespace detail;
#ifdef _WIN32
    ipc_handle pipe(private_pipe(endpoint));
    if (pipe.value == INVALID_HANDLE_VALUE) return false;
    ipc_handle event(CreateEventA(nullptr, TRUE, FALSE, nullptr));
    if (!event.value) return false;
    while (!stop.load()) {
      ResetEvent(event.value);
      OVERLAPPED connection = {};
      connection.hEvent = event.value;
      if (!ConnectNamedPipe(pipe.value, &connection)) {
        const auto error = GetLastError();
        if (error == ERROR_IO_PENDING) {
          DWORD bytes;
          if (!pipe_wait(pipe.value, connection, bytes, stop, (ipc_clock::time_point::max)())) {
            if (stop.load()) break;
            const auto failure = GetLastError();
            if (failure != ERROR_NO_DATA && failure != ERROR_BROKEN_PIPE) return false;
            DisconnectNamedPipe(pipe.value);
            continue;
          }
        } else if (error != ERROR_PIPE_CONNECTED) {
          if (error != ERROR_NO_DATA && error != ERROR_BROKEN_PIPE) return false;
          DisconnectNamedPipe(pipe.value);
          continue;
        }
      }

      const auto read = [&](char& byte, ipc_clock::time_point deadline) {
        if (stop.load() || ipc_clock::now() >= deadline) return false;
        ResetEvent(event.value);
        OVERLAPPED operation = {};
        operation.hEvent = event.value;
        DWORD bytes = 0;
        const bool ok = ReadFile(pipe.value, &byte, 1, &bytes, &operation) ||
          (GetLastError() == ERROR_IO_PENDING && pipe_wait(pipe.value, operation, bytes, stop, deadline));
        return ok && bytes == 1;
      };
      const auto write = [&](const std::string& payload, ipc_clock::time_point deadline) {
        size_t sent = 0;
        while (sent < payload.size() && !stop.load() && ipc_clock::now() < deadline) {
          ResetEvent(event.value);
          OVERLAPPED operation = {};
          operation.hEvent = event.value;
          DWORD bytes = 0;
          const auto count = static_cast<DWORD>((std::min)(payload.size() - sent, size_t(65536)));
          const bool ok = WriteFile(pipe.value, payload.data() + sent, count, &bytes, &operation) ||
            (GetLastError() == ERROR_IO_PENDING && pipe_wait(pipe.value, operation, bytes, stop, deadline));
          if (!ok || !bytes) return false;
          sent += bytes;
        }
        return sent == payload.size();
      };
      local_session(read, write);
      DisconnectNamedPipe(pipe.value);
    }
#else
    sockaddr_un address = {};
    if (endpoint.empty() || endpoint.size() >= sizeof address.sun_path || endpoint.find('\0') != std::string::npos)
      return false;
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, endpoint.c_str(), endpoint.size() + 1);
    ipc_fd listener(socket(AF_UNIX, SOCK_STREAM, 0));
    if (listener.value < 0 || !ipc_nonblocking(listener.value) ||
        bind(listener.value, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0)
      return false;
    struct stat identity;
    if (lstat(endpoint.c_str(), &identity) != 0 || !S_ISSOCK(identity.st_mode) || identity.st_uid != geteuid())
      return false;
    const ipc_socket_path path = {endpoint.c_str(), identity};
    if (chmod(path.path, S_IRUSR | S_IWUSR) != 0 || listen(listener.value, 4) != 0) return false;

    while (!stop.load()) {
      if (!ipc_ready(listener.value, POLLIN, stop, ipc_clock::time_point::max())) return stop.load();
      ipc_fd client(accept(listener.value, nullptr, nullptr));
      if (client.value < 0 || !ipc_nonblocking(client.value) || !ipc_same_user(client.value)) continue;
#ifdef SO_NOSIGPIPE
      const int enabled = 1;
      if (setsockopt(client.value, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof enabled) != 0) continue;
#endif
#ifdef MSG_NOSIGNAL
      const int send_flags = MSG_NOSIGNAL;
#else
      const int send_flags = 0;
#endif
      const auto read = [&](char& byte, ipc_clock::time_point deadline) {
        while (ipc_ready(client.value, POLLIN, stop, deadline)) {
          const auto count = recv(client.value, &byte, 1, 0);
          if (count >= 0) return count == 1;
          if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) return false;
        }
        return false;
      };
      const auto write = [&](const std::string& payload, ipc_clock::time_point deadline) {
        size_t sent = 0;
        while (sent < payload.size() && ipc_ready(client.value, POLLOUT, stop, deadline)) {
          const auto count = send(client.value, payload.data() + sent, payload.size() - sent, send_flags);
          if (count > 0) sent += static_cast<size_t>(count);
          else if (count == 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) return false;
        }
        return sent == payload.size();
      };
      local_session(read, write);
    }
#endif
    return true;
  }
}
