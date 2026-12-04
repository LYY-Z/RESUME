#ifndef __CAN_BUS_H
#define __CAN_BUS_H

#include <string>
#include <vector>
#include <iostream>
#include <chrono>
#include <stdexcept>

#include <cstdio>
#include <unistd.h>
#include <error.h>
#include <cstring>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>

#include <linux/can.h>
#include <linux/can/raw.h>
#include <linux/can/error.h>

#ifdef USE_LIBSOCKETCAN
#include <libsocketcan.h>
#endif

// https://www.kernel.org/doc/html/latest/networking/can.html

class CanBus
{
public:
  CanBus(std::string bus_name) : bus_name_{ bus_name }
  {
    if (init())
    {
      connected_ = true;
    }
    else
    {
      throw std::invalid_argument("Unknown bus!");
    }
  }

  ~CanBus(void)
  {
    if (connected_)
    {
      ::close(sock_);
#ifdef USE_LIBSOCKETCAN
      can_do_stop(bus_name_.c_str());
#endif
      connected_ = false;
    }
  }

  bool send_recv(const struct can_frame* send_frame, struct can_frame* recv_frame, int timeout_ms = 500)
  {
    if ((send_frame == NULL) || (recv_frame == NULL))
    {
      return false;
    }

    try
    {
      if (send(send_frame, timeout_ms))
      {
        return recv(recv_frame, timeout_ms);
      }
    }
    catch (...)
    {
      throw;
    }
    return false;
  }

  bool send(const struct can_frame* send_frame, int timeout_ms = 500)
  {
    int nbytes;
    struct timeval tv;
    fd_set writefds;

    if (send_frame == NULL)
    {
      return false;
    }

    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    FD_ZERO(&writefds);
    FD_SET(sock_, &writefds);
    nbytes = 0;

    int ret = select((sock_ + 1), NULL, &writefds, NULL, &tv);
    if (ret == -1)
    {
      std::cout << "select() failed" << std::endl;
    }
    else if (ret)
    {
      if (FD_ISSET(sock_, &writefds))
      {
        nbytes = ::write(sock_, send_frame, sizeof(struct can_frame));
        if (nbytes == -1)
        {
          if (1)  //(errno = ENXIO) /* No such device or address */
          {
            throw std::runtime_error("Bus error!");
          }
        }
      }
    }
    else
    {
      // timeout
      std::cout << "select() timed out" << std::endl;
    }

    return (nbytes == sizeof(struct can_frame));
  }

  bool recv(struct can_frame* recv_frame, int timeout_ms = 500)
  {
    int nbytes;
    struct timeval tv;
    fd_set readfds;

    if (recv_frame == NULL)
    {
      return false;
    }

    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    FD_ZERO(&readfds);
    FD_SET(sock_, &readfds);
    nbytes = 0;

    int ret = select((sock_ + 1), &readfds, NULL, NULL, &tv);
    if (ret == -1)
    {
      std::cout << "select() failed" << std::endl;
    }
    else if (ret)
    {
      if (FD_ISSET(sock_, &readfds))
      {
        nbytes = ::read(sock_, recv_frame, sizeof(struct can_frame));
        if (nbytes == -1)
        {
          if (1)  //(errno = ENXIO) /* No such device or address */
          {
            throw std::runtime_error("Bus error!");
          }
        }
      }
    }
    else
    {
      // timeout
      std::cout << "select() timed out" << std::endl;
    }
    return (nbytes == sizeof(struct can_frame));
  }

private:
  bool init(void)
  {
#ifdef USE_LIBSOCKETCAN
    if (can_do_start(bus_name_.c_str()) != 0)
    {
      std::cout << "Failed to can_do_start() for device:" << bus_name_ << std::endl;
      return false;
    }
#endif

    sock_ = socket(PF_CAN, SOCK_RAW, CAN_RAW);
    if (sock_ < 0)
    {
      std::cout << "Failed to socket() for device:" << bus_name_ << std::endl;
      return false;
    }
    struct ifreq ifr;
    strcpy(ifr.ifr_name, bus_name_.c_str());
    int ret = ioctl(sock_, SIOCGIFINDEX, &ifr);
    if (ret != 0)
    {
      std::cout << "Failed to ioctl() for device:" << bus_name_ << std::endl;
      ::close(sock_);
#ifdef USE_LIBSOCKETCAN
      can_do_stop(bus_name_.c_str());
#endif
      return false;
    }

    struct sockaddr_can addr = { 0 };
    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;
    ret = bind(sock_, (struct sockaddr*)&addr, sizeof(addr));
    if (ret != 0)
    {
      std::cout << "Failed to bind() for device:" << bus_name_ << std::endl;
      ::close(sock_);
#ifdef USE_LIBSOCKETCAN
      can_do_stop(bus_name_.c_str());
#endif
      return false;
    }

    return true;
  }
  std::string bus_name_;
  bool connected_;
  int sock_;
};

#endif  // __CAN_BUS_H