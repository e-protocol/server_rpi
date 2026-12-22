#ifndef SIG_HANDLER_HPP
#define SIG_HANDLER_HPP

#include <atomic>
#include <csignal>

/**
 * Description: Catch system signals
 * Target OS:   Linux
 * Version:     1.0
 * Author:      E-protocol
 */
class SigHandler
{
    static inline std::atomic<bool> is_run_{true};
    static void Handle(int){ is_run_.store(false, std::memory_order_release); }

public:
    /**
     * @brief Init system handler
     */
    static void Init()
    {
        is_run_.store(true, std::memory_order_release);
        std::signal(SIGINT, Handle);   //Ctrl+C
        std::signal(SIGTERM, Handle);  //kill / systemd stop
        std::signal(SIGPIPE, SIG_IGN); //termination on tcp close
    }

    static bool IsRun(){ return is_run_.load(std::memory_order_acquire); }  //Check status
    static void Stop(){ is_run_.store(false, std::memory_order_release); }  //Stop system handler
};

#endif /* SIG_HANDLER_HPP */