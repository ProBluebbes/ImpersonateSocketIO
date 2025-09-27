#pragma once
#include <any>
#include <string>
#include <chrono>
#include <iostream>
#include <future>
#include <rapidjson/document.h>
#ifdef _WIN32
#include <curl/curl.h>
#else
#include <curlimpersonate/curl.h>
#endif
#include <unordered_map>
#include <variant>
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

namespace sioimp {

    class client {
    public:
        std::atomic<bool> connected = false;
        std::thread messageThread;
        client();
        ~client();
        bool connect(const char* url, std::string cookie, std::string proxy, std::string proxyAuth);
        void emit(std::string event);
        void emit(std::string event, std::string data);
        void emit(std::string event, std::string data, std::string data2);
        void emit(std::string event, std::string data, std::string data2, std::string data3);

        struct VoidCallback {
            std::function<void()> fn;
        };

        struct StringCallback {
            std::function<void(const std::string&)> fn;
        };

        struct JsonCallback {
            std::function<void(const rapidjson::Value&)> fn;
        };

        using CallbackVariant = std::variant<VoidCallback, StringCallback, JsonCallback>;

        template <typename Func>
        void on(const std::string& event, Func&& callback) {
            callbacks[event] = wrapCallback(std::forward<Func>(callback));
        }

    private:
        std::unordered_map<std::string, CallbackVariant> callbacks;
        rapidjson::Document doc;
        CURL* curl = nullptr;
        std::mutex mutex;
        char buffer[2048];
        bool readNextFrame(std::chrono::seconds timeout);
        void messageHandler();

        CallbackVariant wrapCallback(const std::function<void()>& cb) {
            return VoidCallback{ cb };
        }

        CallbackVariant wrapCallback(const std::function<void(const std::string&)>& cb) {
            return StringCallback{ cb };
        }

        CallbackVariant wrapCallback(const std::function<void(const rapidjson::Value&)>& cb) {
            return JsonCallback{ cb };
        }

        template <typename F>
        CallbackVariant wrapCallback(F&& f) {
            if constexpr (std::is_invocable_r_v<void, F>) {
                return VoidCallback{ std::forward<F>(f) };
            }
            else if constexpr (std::is_invocable_r_v<void, F, const std::string&>) {
                return StringCallback{ std::forward<F>(f) };
            }
            else if constexpr (std::is_invocable_r_v<void, F, const rapidjson::Value&>) {
                return JsonCallback{ std::forward<F>(f) };
            }
            else {
                static_assert(sizeof(F) == 0, "Unsupported callback signature");
            }
        }

    };

} // sio

