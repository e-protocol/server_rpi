#ifndef SERVER_AGREGATOR_H
#define SERVER_AGREGATOR_H

#include "json_parser.h"
#include "server.h"
#include "../libs/fast_serial/inc/utility.h"
#include <vector>

/**
 * @brief class for operating events from multiple servers
 */
class ServerAgregator
{
    struct ServerInstance
    {
        std::unique_ptr<fast_tcp::Server> server;
        std::unique_ptr<std::thread> thread;
    };

    using Event = fast_tcp::Event<ZCPtr<fast_tcp::TCPBuffer>>;
    std::vector<ServerInstance> servers;
    AQueue<Event, MAX_EVENT> eventq_;
    
    ZCPool<ZCPtr<fast_serial::Buffer>, MAX_EVENT> cmd_pool;
    AQueue<ZCPtr<fast_serial::Buffer>, MAX_EVENT> cmdq_;

    std::condition_variable cv_;
    std::mutex mtx_;

public:
    ServerAgregator();
    ~ServerAgregator();
    void Run();                                                                 ///< Listen for server events and process
    bool IsCmd();                                                               ///< Get if has cmd from server 
    ZCPtr<fast_serial::Buffer> GetCmd();                                        ///< Get cmd as ptr to memory pool

private:
    void RunServer(const std::unique_ptr<fast_tcp::Server>& s);                  ///< Wait for server instance event and push it to shared queue
};

#endif /*SERVER_AGREGATOR_H*/