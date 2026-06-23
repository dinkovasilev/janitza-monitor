#pragma once

#include <string>

#include "Database.hpp"
#include "Config.hpp"
#include "Log.hpp"
#include "httplib.h"
class WebServer {
public:
    WebServer(Database& db, const Config& config, tmplog::Logger& log,int port = 8080);
    bool run();
    void stop();
    void add_healthcheck();
    bool is_running();
    void server_endpoints();
    int get_port() const;

private:
    Database& db_;
    httplib::Server svr;
    const Config& config_; 
    tmplog::Logger& log;
    int port_;
};
