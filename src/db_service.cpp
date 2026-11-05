#include "db_service.hpp"
#include "native_service.hpp"
#include "service_registry.hpp"

#include "db_native_process.hpp"

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>

namespace waos::native_host {
  namespace {

    waos::db_native_process::options::mode resolve_mode(
        const std::string& service_type, const service_create_opts& opts) {
      if(opts.store_mode == "key_store" || service_type == "key_store") {
        return waos::db_native_process::options::mode::key_store;
      }
      return waos::db_native_process::options::mode::kv;
    }

    waos::db_native_process::options make_options(
        std::uint32_t id,
        std::uint32_t socket_count,
        const service_create_opts& opts,
        waos::db_native_process::options::mode mode) {
      waos::db_native_process::options out;
      out.store_mode = mode;
      out.data_dir = opts.data_dir;
      out.process_id = id;
      out.socket_count = socket_count;
      out.buf_size = opts.buf_size == 0 ? 65536 : opts.buf_size;
      out.flush_threshold = 64 * 1024;
      // Optional test override of the 64 KiB default.
      if(const char* env = std::getenv("ODB_NATIVE_FLUSH_THRESHOLD")) {
        const unsigned long long parsed = std::strtoull(env, nullptr, 10);
        if(parsed > 0) {
          out.flush_threshold = static_cast<std::size_t>(parsed);
        }
      }
      return out;
    }

    class db_service final : public native_service {
      public:
        db_service(
            std::uint32_t id,
            std::uint32_t socket_count,
            const service_create_opts& opts,
            waos::db_native_process::options::mode mode)
            : db_(make_options(id, socket_count, opts, mode)) {}

        waos::native::native_process& process() override { return db_.process(); }

        void on_socket_opened(std::uint32_t socket) override {
          if(socket == 0) {
            db_.open_control_socket();
          }
        }

        void set_io_wake(std::function<void()> cb) override {
          db_.set_io_wake(std::move(cb));
        }

        void kill() override { db_.kill(); }

      private:
        waos::db_native_process db_;
    };

  }

  void register_db_service() {
    registry().register_service(
        "db",
        [](std::uint32_t id, std::uint32_t socket_count, const service_create_opts& opts) {
          return std::make_unique<db_service>(
              id, socket_count, opts, resolve_mode("db", opts));
        });
    registry().register_service(
        "key_store",
        [](std::uint32_t id, std::uint32_t socket_count, const service_create_opts& opts) {
          return std::make_unique<db_service>(
              id, socket_count, opts, resolve_mode("key_store", opts));
        });
  }

}
