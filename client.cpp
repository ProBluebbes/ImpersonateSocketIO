#include "client.h"

namespace sioimp {

    client::client() {

    }

    client::~client()
    {
        if (curl != nullptr)
            curl_easy_cleanup(curl);

        if (messageThread.joinable())
            messageThread.join();
    }

    bool client::connect(const char* url, std::string cookie, std::string proxy, std::string proxyAuth) {
        curl = curl_easy_init();
        #ifdef __APPLE__
        curl_easy_impersonate(curl, "firefox135", true);
        #endif
        curl_easy_setopt(curl, CURLOPT_URL, url);
        curl_easy_setopt(curl, CURLOPT_COOKIE, cookie.c_str());
        curl_easy_setopt(curl, CURLOPT_CONNECT_ONLY, 2L);
        curl_easy_setopt(curl, CURLOPT_PROXY, proxy.c_str());
        curl_easy_setopt(curl, CURLOPT_PROXYUSERPWD, proxyAuth.c_str());
        curl_easy_setopt(curl, CURLOPT_PROXYTYPE, CURLPROXY_HTTPS);

        CURLcode res = curl_easy_perform(curl);

        if (res != CURLE_OK) {
            std::cerr << "curl_easy_perform() failed: " << res << std::endl;
            return false;
        }

        if (!readNextFrame(std::chrono::seconds(20))) {
            std::cerr << "failed to read frame" << std::endl;
            return false;
        }

        if (buffer[0] != '0') { //if incorrect opening packet type
            std::cerr << "opening packet is not correct: " << buffer << std::endl;
            return false;
        }

        doc.Parse(buffer + 1);
        if (doc.HasParseError()) {
            std::cout << "Error: " << doc.GetParseError() << " at offset " << doc.GetErrorOffset() << ": " << buffer << std::endl;
            return false;
        }

        if (!doc.HasMember("sid")) {
			std::cerr << "Error: sid not found in opening packet" << buffer << std::endl;
			return false;
		}

        size_t sent = 0;
        if (curl_ws_send(curl, "40", 2, &sent, 0, CURLWS_TEXT) != CURLE_OK) { //send opening packet
            return false;
        }

        messageThread = std::thread(&client::messageHandler, this);
        return true;
    }

    void client::emit(std::string event)
    {
        size_t sent = 0;
        std::string message = "42[\"" + event + "\"]";
        std::unique_lock<std::mutex> lock(mutex);
        CURLcode res = curl_ws_send(curl, message.c_str(), message.length(), &sent, 0, CURLWS_TEXT);
        lock.unlock();
        if (res == CURLE_OK) {
            std::cout << "Sent message: " << message << std::endl;
        }
        else {
            std::cerr << "Failed to send message: " << res << std::endl;
        }
    }

    void client::emit(std::string event, std::string data)
    {
        size_t sent = 0;
		std::string message = "42[\"" + event + "\",\"" + data + "\"]";
        std::unique_lock<std::mutex> lock(mutex);
		CURLcode res = curl_ws_send(curl, message.c_str(), message.length(), &sent, 0, CURLWS_TEXT);
        lock.unlock();
		if (res == CURLE_OK) {
			std::cout << "Sent message: " << message << std::endl;
		}
		else {
			std::cerr << "Failed to send message: " << res << std::endl;
		}
    }

    void client::emit(std::string event, std::string data, std::string data2)
    {
        size_t sent = 0;
        std::string message = "42[\"" + event + "\",\"" + data + "\",\"" + data2 + "\"]";
        std::unique_lock<std::mutex> lock(mutex);
        CURLcode res = curl_ws_send(curl, message.c_str(), message.length(), &sent, 0, CURLWS_TEXT);
        lock.unlock();
        if (res == CURLE_OK) {
            std::cout << "Sent message: " << message << std::endl;
        }
        else {
            std::cerr << "Failed to send message: " << res << std::endl;
        }
    }

    void client::emit(std::string event, std::string data, std::string data2, std::string data3)
    {
        size_t sent = 0;
        std::string message = "42[\"" + event + "\",\"" + data + "\",\"" + data2 + + "\",\"" + data3 + "\"]";
        std::unique_lock<std::mutex> lock(mutex);
        CURLcode res = curl_ws_send(curl, message.c_str(), message.length(), &sent, 0, CURLWS_TEXT);
        lock.unlock();
        if (res == CURLE_OK) {
            std::cout << "Sent message: " << message << std::endl;
        }
        else {
            std::cerr << "Failed to send message: " << res << std::endl;
        }
    }

    bool client::readNextFrame(std::chrono::seconds timeout) {
        auto future = std::async(std::launch::async, [&]() {
            CURLcode res = CURLE_AGAIN;
            size_t offset = 0;

            while (res == CURLE_AGAIN || res == CURLE_BAD_FUNCTION_ARGUMENT) {
                size_t recv;
                const curl_ws_frame* meta;
                std::unique_lock<std::mutex> lock(mutex);
                res = curl_ws_recv(curl, buffer + offset, sizeof(buffer) - offset, &recv, &meta);
                mutex.unlock();
                offset += recv;

                if (res == CURLE_OK) {
                    if (meta->bytesleft == 0) {
                        buffer[recv] = '\0';
                        break;
                    }
                    if (meta->bytesleft > sizeof(buffer) - offset) { //check later; not really being recognized - probably ok
                        res = CURLE_TOO_LARGE;
                        std::cerr << "Error: CURL_TOO_LARGE" << std::endl;
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        });

        auto status = future.wait_for(timeout);

        if (status == std::future_status::ready) {
            return true;
        }
        return false;
    }

    void client::messageHandler()
    {
        CURLcode res;

        while (true) {
            if (!readNextFrame(std::chrono::seconds(20))) {
                std::cerr << "Failed to read frame for some reason" << std::endl;
                continue;
            }

            if (std::strcmp(buffer, "2") == 0) {
                size_t sentHeartbeat = 0;
                std::string heartbeat = "3";
                std::unique_lock<std::mutex> lock(mutex);
                res = curl_ws_send(curl, heartbeat.c_str(), heartbeat.length(), &sentHeartbeat, 0, CURLWS_TEXT);
                lock.unlock();
                if (res == CURLE_OK) {
                    std::cout << "Sent heartbeat: " << heartbeat << std::endl;
                }
                else {
                    std::cerr << "Failed to send heartbeat: " << res << std::endl;
                }
            } else if (std::strncmp(buffer, "42", 2) == 0) {
                doc.Parse(buffer + 2);
                if (doc.HasParseError()) {
					std::cout << "Message Handler Error: " << doc.GetParseError() << " at offset " << doc.GetErrorOffset() << ": " << buffer << std::endl;
                    continue;
				}

                if (!doc.IsArray()) {
					std::cerr << "Message Handler Error: Not an array: " << buffer << std::endl;
					continue;
				}

                auto it = callbacks.find(doc[0].GetString());
                if (it == callbacks.end()) return;

                const auto& cb = it->second;

                if (std::holds_alternative<VoidCallback>(cb)) {
                    std::get<VoidCallback>(cb).fn();
                }
                else if (std::holds_alternative<StringCallback>(cb)) {
                    if (doc[1].IsObject() || doc[1].IsArray()) {
                        rapidjson::StringBuffer sb;
                        rapidjson::Writer<rapidjson::StringBuffer> writer(sb);
                        std::thread([&cb, &sb]() {
                            std::get<StringCallback>(cb).fn(sb.GetString());
                        }).detach();
                    } else {
                        std::string data = doc[1].GetString();
                        std::thread([&cb, &data]() {
                            std::get<StringCallback>(cb).fn(data);
                        }).detach();
                    }
                }
                else if (std::holds_alternative<JsonCallback>(cb)) {
                    /*
                    if (doc.Parse(doc[1].GetString()).HasParseError()) {
                        std::cerr << "JSON parse error\n";
                        return;
                    }*/
                    //std::get<std::function<void(const rapidjson::Value)>>(cb)(rapidjson::Value(doc[1], doc.GetAllocator()));
                    std::get<JsonCallback>(cb).fn(doc[1]);
                }
            }
        }
    }


} // sio