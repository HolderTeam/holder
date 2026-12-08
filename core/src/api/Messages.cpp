// The contract's message operations (contract/interface/messages).
#include "api/Contract.h"

#include "api/CoreErrors.h"
#include "message/HolderMessage.h"

#include <string>
#include <utility>

namespace holder::contract {
namespace {

DeviceRequest to_contract(const holder::message::DeviceRequest& request) {
  return DeviceRequest{request.public_key, request.device_name, request.repository};
}

template <class Body> decltype(auto) with_message_errors(Body&& body) {
  try {
    return with_contract_errors(std::forward<Body>(body));
  } catch (const holder::message::MessageInvalid& error) {
    throw InvalidArgument(std::string("That file can't be opened: ") + error.what() + ".");
  }
}

} // namespace

HolderMessageSummary read_holder_message(holder_context&, const HolderMessageRead& request) {
  return with_message_errors([&] {
    const auto envelope = holder::message::read(request.message);
    HolderMessageSummary summary;
    summary.id = envelope.id;
    summary.created_at = envelope.created_at;
    summary.project_id = envelope.project_id;
    summary.project_name = envelope.project_name;
    summary.from_device = envelope.from_device;
    if (envelope.type == holder::message::kDeviceRequest) {
      summary.type = HolderMessageSummaryType::DeviceRequest;
      summary.device_request = to_contract(holder::message::device_request_from(envelope.payload));
    } else {
      summary.type = HolderMessageSummaryType::RecoveryKey;
    }
    return summary;
  });
}

HolderMessageFile write_device_request_message(
    holder_context&,
    const DeviceRequestMessageRequest& request
) {
  return with_message_errors([&] {
    const auto checked = holder::message::checked(holder::message::DeviceRequest{
        request.request.public_key,
        request.request.device_name,
        request.request.repository,
    });
    holder::message::Envelope envelope;
    envelope.type = holder::message::kDeviceRequest;
    envelope.project_id = request.project_id;
    envelope.project_name = request.project_name;
    envelope.from_device = checked.device_name;
    envelope.payload = holder::message::device_request_payload(checked);
    auto text = holder::message::write(envelope);
    const auto id = holder::message::read(text).id;
    return HolderMessageFile{
        id,
        std::move(text),
        holder::message::file_name({request.project_name, checked.device_name, "key-request"}),
    };
  });
}

} // namespace holder::contract
