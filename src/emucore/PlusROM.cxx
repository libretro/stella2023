//============================================================================
//
//   SSSS    tt          lll  lll
//  SS  SS   tt           ll   ll
//  SS     tttttt  eeee   ll   ll   aaaa
//   SSSS    tt   ee  ee  ll   ll      aa
//      SS   tt   eeeeee  ll   ll   aaaaa  --  "An Atari 2600 VCS Emulator"
//  SS  SS   tt   ee      ll   ll  aa  aa
//   SSSS     ttt  eeeee llll llll  aaaaa
//
// Copyright (c) 1995-2024 by Bradford W. Mott, Stephen Anthony
// and the Stella Team
//
// See the file "License.txt" for information on usage and redistribution of
// this file, and for a DISCLAIMER OF ALL WARRANTIES.
//============================================================================

#include <regex>

#include <retro_atomic.h>

#include "bspf.hxx"
#include "PlusROM.hxx"
#include "Logger.hxx"
#include "Version.hxx"
#include "Settings.hxx"
#include "CartDetector.hxx"

#if defined(HTTP_LIB_SUPPORT)
  #include <net/net_compat.h>
  #include <net/net_http.h>
  #include <rthreads/rthreads.h>

  #ifdef _MSC_VER
    #pragma comment(lib, "ws2_32.lib")
  #endif

namespace {
  constexpr int MAX_CONCURRENT_REQUESTS = 5;
  constexpr int TIMEOUT_MSEC            = 3000;

  constexpr uInt16 WRITE_TO_BUFFER      = 0x1FF0;
  constexpr uInt16 WRITE_SEND_BUFFER    = 0x1FF1;
  constexpr uInt16 RECEIVE_BUFFER       = 0x1FF2;
  constexpr uInt16 RECEIVE_BUFFER_SIZE  = 0x1FF3;
} // namespace
#endif

class PlusROMRequest {
  public:
    struct Destination {
      Destination(string_view _host, string_view _path)
        : host{_host}, path{_path} {}

      string host;
      string path;
    };

    struct PlusStoreId {
      PlusStoreId(string_view _nick, string_view _id)
        : nick{_nick}, id{_id} {}

      string nick;
      string id;
    };

    enum class State : uInt8 {
      created,
      pending,
      done,
      failed
    };

  public:
    PlusROMRequest(const Destination& destination, const PlusStoreId& id,
                   const uInt8* request, uInt8 requestSize)
      : myDestination{destination}, myId{id}, myRequestSize{requestSize}
    {
      retro_atomic_int_init(&myState, static_cast<int>(State::created));
      memcpy(myRequest.data(), request, myRequestSize);
    }
    ~PlusROMRequest() { free(myResponse); }

  #if defined(HTTP_LIB_SUPPORT)
    void execute() {
      setState(State::pending);

      const string url = "http://" + myDestination.host + myDestination.path;
      const string headers = string{"PlusROM-Info: agent=Stella; ver="} +
        STELLA_VERSION + "; id=" + myId.id + "; nick=" + myId.nick + "\r\n";
      string error = "failed";
      struct http_t* http = nullptr;
      struct http_connection_t* connection =
        net_http_connection_new(url.c_str(), "POST", nullptr);

      if(connection)
      {
        while(!net_http_connection_iterate(connection)) { }

        if(net_http_connection_done(connection))
        {
          net_http_connection_set_headers(connection, headers.c_str());
          net_http_connection_set_content(connection, "application/octet-stream",
                                          myRequestSize, myRequest.data());
          http = net_http_new_isolated(connection);
        }
      }

      if(http)
      {
        bool done = false;

        // Parks on the socket until the transfer can go on
        while(!(done = net_http_update(http, nullptr, nullptr)) &&
              net_http_wait(http, TIMEOUT_MSEC)) { }

        if(done && net_http_status(http) > 0 && net_http_status(http) != 200)
          error = "failed with HTTP status " + std::to_string(net_http_status(http));
        else if(done && !net_http_error(http))
        {
          // The buffer is ours from here on
          myResponse = net_http_data(http, &myResponseSize, false);

          if(myResponse && myResponseSize > 0 && myResponse[0] == myResponseSize - 1)
            error.clear();
          else
            error = "invalid response";
        }
        net_http_delete(http);
      }

      if(connection)
        net_http_connection_free(connection);

      if(!error.empty())
        Logger::error("PlusCart: request to " + url + ": " + error);

      setState(error.empty() ? State::done : State::failed);
    }

    [[nodiscard]] State getState() const {
      return static_cast<State>(retro_atomic_load_acquire_int(&myState));
    }

    [[nodiscard]] const Destination& getDestination() const
    {
      return myDestination;
    }

    [[nodiscard]] const PlusStoreId& getPlusStoreId() const
    {
      return myId;
    }

    std::pair<size_t, const uInt8*> getResponse() {
      if (getState() != State::done) throw runtime_error("invalid access to response");

      return { myResponseSize - 1, myResponse + 1 };
    }
  #endif

  private:
    void setState(State state) {
      retro_atomic_store_release_int(&myState, static_cast<int>(state));
    }

  private:
    // The response belongs to the emulation once this says so
    retro_atomic_int_t myState;

    Destination myDestination;
    PlusStoreId myId;

    std::array<uInt8, 256> myRequest;
    uInt8 myRequestSize{0};

    // The response body as received, its first byte holds the size of the rest
    uInt8* myResponse{nullptr};
    size_t myResponseSize{0};

  private:
    PlusROMRequest(const PlusROMRequest&) = delete;
    PlusROMRequest(PlusROMRequest&&) = delete;
    PlusROMRequest& operator=(const PlusROMRequest&) = delete;
    PlusROMRequest& operator=(PlusROMRequest&&) = delete;
};

#if defined(HTTP_LIB_SUPPORT)
namespace {
  void executeRequest(void* data)
  {
    auto* job = static_cast<shared_ptr<PlusROMRequest>*>(data);

    (*job)->execute();
    delete job;
  }
} // namespace
#endif

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
PlusROM::PlusROM(const Settings& settings, const Cartridge& cart)
  : mySettings{settings},
    myCart{cart}
{
  myRxBuffer.fill(0);
  myTxBuffer.fill(0);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool PlusROM::initialize(const ByteBuffer& image, size_t size)
{
#if defined(HTTP_LIB_SUPPORT)
  // Host and path are stored at the NMI vector
  size_t i = ((image[size - 5] - 16) << 8) | image[size - 6];  // NMI @ $FFFA
  if(i >= size)
    return myIsPlusROM = false;  // Invalid NMI

  // Path stored first, 0-terminated
  string path;
  while(i < size && image[i] != 0)
    path += static_cast<char>(image[i++]);

  // Did we get a valid, 0-terminated path?
  if(i >= size || image[i] != 0 || !isValidPath(path))
    return myIsPlusROM = false;  // Invalid path

  i++;  // advance past 0 terminator

  // Host stored next, 0-terminated
  string host;
  while(i < size && image[i] != 0)
    host += static_cast<char>(image[i++]);

  // Did we get a valid, 0-terminated host?
  if(i >= size || image[i] != 0 || !isValidHost(host))
    return myIsPlusROM = false;  // Invalid host

  myHost = host;
  myPath = path;

  reset();

  return myIsPlusROM = CartDetector::isProbablyPlusROM(image, size);
#else
  return myIsPlusROM = false;
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool PlusROM::peekHotspot(uInt16 address, uInt8& value)
{
#if defined(HTTP_LIB_SUPPORT)
  if(myCart.hotspotsLocked()) return false;

  switch(address & 0x1FFF)
  {
    // invalid reads from write addresses
    case WRITE_TO_BUFFER:     // Write byte to Tx buffer
      myTxBuffer[myTxPos++] = address & 0xff; // TODO: value is undetermined
      break;

    case WRITE_SEND_BUFFER:   // Write byte to Tx buffer and send to backend
                              // (and receive into Rx buffer)
      myTxBuffer[myTxPos++] = address & 0xff; // TODO: value is undetermined
      send();
      break;

    // valid reads
    case RECEIVE_BUFFER:      // Read next byte from Rx buffer
      receive();
      value = myRxBuffer[myRxReadPos];
      if (myRxReadPos != myRxWritePos) myRxReadPos++;
      return true;

    case RECEIVE_BUFFER_SIZE: // Get number of unread bytes in Rx buffer
      receive();
      value = myRxWritePos - myRxReadPos;
      return true;

    default:  // satisfy compiler
      break;
  }
#endif
  return false;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool PlusROM::pokeHotspot(uInt16 address, uInt8 value)
{
#if defined(HTTP_LIB_SUPPORT)
  if(myCart.hotspotsLocked()) return false;

  switch(address & 0x1FFF)
  {
    // valid writes
    case WRITE_TO_BUFFER:     // Write byte to Tx buffer
      myTxBuffer[myTxPos++] = value;
      return true;

    case WRITE_SEND_BUFFER:   // Write byte to Tx buffer and send to backend
                              // (and receive into Rx buffer)
      myTxBuffer[myTxPos++] = value;
      send();
      return true;

    // invalid writes to read addresses
    case RECEIVE_BUFFER:      // Read next byte from Rx buffer
      receive();
      if(myRxReadPos != myRxWritePos) myRxReadPos++;
      break;

    case RECEIVE_BUFFER_SIZE: // Get number of unread bytes in Rx buffer
      receive();
      break;

    default:  // satisfy compiler
      break;
  }
#endif
  return false;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool PlusROM::save(Serializer& out) const
{
  try
  {
    out.putByteArray(myRxBuffer.data(), myRxBuffer.size());
    out.putByteArray(myTxBuffer.data(), myTxBuffer.size());
    out.putInt(myRxReadPos);
    out.putInt(myRxWritePos);
    out.putInt(myTxPos);
  }
  catch(...)
  {
    cerr << "ERROR: PlusROM::save\n";
    return false;
  }

  return true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool PlusROM::load(Serializer& in)
{
  myPendingRequests.clear();

  try
  {
    in.getByteArray(myRxBuffer.data(), myRxBuffer.size());
    in.getByteArray(myTxBuffer.data(), myTxBuffer.size());
    myRxReadPos = in.getInt();
    myRxWritePos = in.getInt();
    myTxPos = in.getInt();
  }
  catch(...)
  {
    cerr << "ERROR: PlusROM::load\n";
    return false;
  }

  return true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PlusROM::reset()
{
  myRxReadPos = myRxWritePos = myTxPos = 0;
  myPendingRequests.clear();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool PlusROM::isValidHost(string_view host)
{
  // TODO: This isn't 100% either, as we're supposed to check for the length
  //       of each part between '.' in the range 1 .. 63
  //  Perhaps a better function will be included with whatever network
  //  library we decide to use
  static const std::regex rgx(R"(^(([a-z0-9]|[a-z0-9][a-z0-9\-]*[a-z0-9])\.)*([a-z0-9]|[a-z0-9][a-z0-9\-]*[a-z0-9])$)", std::regex_constants::icase);

  return std::regex_match(host.cbegin(), host.cend(), rgx);
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool PlusROM::isValidPath(string_view path)
{
  // TODO: This isn't 100%
  //  Perhaps a better function will be included with whatever network
  //  library we decide to use
  for(auto c: path)
    if(!((c > 44 && c < 58) || (c > 64 && c < 91) || (c > 96 && c < 122)))
      return false;

  return true;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PlusROM::send()
{
#if defined(HTTP_LIB_SUPPORT)
  if (myPendingRequests.size() >= MAX_CONCURRENT_REQUESTS) {
    // Try to make room by consuming any requests that have completed.
    receive();
  }

  if (myPendingRequests.size() >= MAX_CONCURRENT_REQUESTS) {
    Logger::error("PlusCart: max number of concurrent requests exceeded");

    myTxPos = 0;
    return;
  }

  string id = mySettings.getString("plusroms.id");

  if(id == EmptyString)
    id = mySettings.getString("plusroms.fixedid");

  if(id != EmptyString)
  {
    const string nick = mySettings.getString("plusroms.nick");
    auto request = make_shared<PlusROMRequest>(
      PlusROMRequest::Destination(myHost, "/" + myPath),
      PlusROMRequest::PlusStoreId(nick, id),
      myTxBuffer.data(),
      myTxPos
      );

    myTxPos = 0;

    // We push to the back in order to avoid reverse_iterator in receive()
    myPendingRequests.push_back(request);

    // The thread owns a copy of the shared_ptr for as long as it is running.
    // Thus we can safely evict the request from the deque at any time, and
    // the thread doesn't touch anything else. receive() reports the outcome.
    auto* job = new shared_ptr<PlusROMRequest>(request);
    sthread_t* thread = network_init() ? sthread_create(&executeRequest, job) : nullptr;

    if(thread)
      sthread_detach(thread);
    else
    {
      delete job;
      myPendingRequests.pop_back();
      Logger::error("PlusCart: unable to start request");
    }
  }
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void PlusROM::receive()
{
#if defined(HTTP_LIB_SUPPORT)
  auto iter = myPendingRequests.begin();

  while(iter != myPendingRequests.end()) {
    switch((*iter)->getState()) {
      case PlusROMRequest::State::failed:
        myMsgCallback("PlusROM data receiving failed!");
        // Request has failed? -> remove it and start over
        myPendingRequests.erase(iter);
        iter = myPendingRequests.begin();
        continue;

      case PlusROMRequest::State::done:
      {
        myMsgCallback("PlusROM data received successfully");
        // Request has finished sucessfully? -> consume the response, remove it
        // and start over
        const auto [responseSize, response] = (*iter)->getResponse();

        for(uInt8 i = 0; i < responseSize; i++)
          myRxBuffer[myRxWritePos++] = response[i];

        myPendingRequests.erase(iter);
        iter = myPendingRequests.begin();
        continue;
      }

      default:
        iter++;
    }
  }
#endif
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
ByteArray PlusROM::getSend() const
{
  ByteArray arr;

  for(int i = 0; i < myTxPos; ++i)
    arr.push_back(myTxBuffer[i]);

  return arr;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
ByteArray PlusROM::getReceive() const
{
  ByteArray arr;

  for(uInt8 i = myRxReadPos; i != myRxWritePos; ++i)
    arr.push_back(myRxBuffer[i]);

  return arr;
}
