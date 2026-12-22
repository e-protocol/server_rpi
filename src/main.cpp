#include "../inc/defines.h"
#include "server.h"
#include "fast_serial/inc/rs485.h"
#include "sig_handler.hpp"
#include "json_parser.h"
#include "server_agregator.h"

int main()
{
    SigHandler::Init();
    if(!JsonParser::Get().Init()) return 0;

    ServerAgregator ag;

    //Uart Loop
    //------------------------------------------
    auto& uart_config = JsonParser::Get().GetUartConfig();
    fast_serial::Baudrate baud;

    if(!fast_serial::ToBaudrate(uart_config.baudrate, baud))
    {
        Log::Write("Error: Invalid uart speed in config file");
        return 0;
    }

    fast_serial::RS485 serial(uart_config.serial_port, baud, uart_config.de_pin);
    try{ serial.Open(); }
    catch(...){ Log::Write("Error: unable to open uart port. Emergency shutdown."); return 0; }

    std::thread serial_thread([&]()
    {
        using RSEvent = fast_serial::RS485::RsEvent;
        using EventType = fast_serial::EventType;
        auto time_now = []() { return std::chrono::steady_clock::now(); };
        UartConfig config = JsonParser::Get().GetUartConfig();
        const int max_dev = g_devices.size();
        int i = 0;

        while(SigHandler::IsRun())
        {
            //!!!!
            //Request loop
            // if(ag.IsCmd())   //cmd request
            // {
            //     auto ptr = ag.GetCmd();
            //     serial.Write();
            // }
            // else //standard request
            // {
            //     serial.Write();
            // }

            //Read response
            //------------------------------------------
            RSEvent event;
            serial.Wait(event, config.req_interval);

            switch(event.ev)
            {
                case(EventType::DATA): 
                {
                    break;
                }
                case(EventType::ERROR):
                case(EventType::TIMEOUT): break;
                default: break;
            }
            if(++i == max_dev) i = 0;
        }
    });

    //Server Loop
    //------------------------------------------
    ag.Run();
    //------------------------------------------

    SigHandler::Stop();
    serial_thread.join();
    return 0;
}