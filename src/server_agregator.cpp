#include "server_agregator.h"
#include "sig_handler.hpp"

ServerAgregator::ServerAgregator()
{
    const std::vector<ServerConfig>& v = JsonParser::Get().GetServerConfig();

    for(int i = 0; i < v.size(); ++i)
    {
        servers[i].server = std::make_unique<fast_tcp::Server>(v.at(i).ip, v.at(i).port, 1, 3);
        servers[i].thread = std::make_unique<std::thread>(&ServerAgregator::RunServer, this, std::ref(servers[i].server));
        servers[i].server->Start();
    }
}

ServerAgregator::~ServerAgregator()
{
    SigHandler::Stop();
    
    for(auto& elem : servers)
    {
        elem.server->Stop();
        elem.thread->join();
    }
}

void ServerAgregator::RunServer(const std::unique_ptr<fast_tcp::Server>& s)
{
    while(SigHandler::IsRun())
    {
        Event event;
        if(!s->Wait(event, 100)) continue;
        eventq_.Push(std::move(event));
        { std::lock_guard<std::mutex> lock(mtx_); }
        cv_.notify_one();
    }
}

void ServerAgregator::Run()
{
   while(SigHandler::IsRun())
    {
        bool ok = false;
        auto ev = eventq_.Pop(ok);

        if(!ok)
        {
            std::unique_lock<std::mutex> lock(mtx_);
            cv_.wait_for(lock, std::chrono::milliseconds(SERVER_TIMEOUT), [this]() 
            { 
                return eventq_.Size() > 0 || !SigHandler::IsRun(); 
            });
            continue;
        }

        switch(ev.ev)
        {
            case(fast_tcp::EventType::CONNECTED):    break;
            case(fast_tcp::EventType::DISCONNECTED): break;
            case(fast_tcp::EventType::PACKAGE):      break;
            default: break;
        }
    }
}

bool ServerAgregator::IsCmd() { return cmdq_.Size() > 0; }

ZCPtr<fast_serial::Buffer> ServerAgregator::GetCmd()
{ 
    bool ok;
    return cmdq_.Pop(ok);
}