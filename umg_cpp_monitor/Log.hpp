#pragma once
#include <iostream>
#include <fstream>
#include <string>
#include <mutex>
#include <chrono>
#include <iomanip>
namespace tmplog
{
    class Logger
    {
    public:
        explicit Logger(const std::string &filename)
            : log_file(filename, std::ios::app) // append mode
        {
            if (!log_file.is_open())
            {
                throw std::runtime_error("Unable to open log file: " + filename);
            }
        }

        ~Logger()
        {
            if (log_file.is_open())
            {
                log_file.close();
            }
        }

        void log(const std::string &message)
        {
            std::lock_guard<std::mutex> lock(mutex); // Thread-safe logging
            auto time = current_time();
            log_file << time << " - " << message << std::endl;
            std::cout << time << " - " << message << std::endl;
        }

    private:
        std::ofstream log_file;
        std::mutex mutex;

        std::string current_time() const
        {
            auto now = std::chrono::system_clock::now();
            auto in_time = std::chrono::system_clock::to_time_t(now);
            std::tm tm{};
            localtime_r(&in_time, &tm);

            std::ostringstream oss;
            oss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");
            return oss.str();
        }
    };
}
