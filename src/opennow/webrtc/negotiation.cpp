#include "webrtc_session.hpp"
#include "nvst_sdp.hpp"
#include "signaling_diagnostics.hpp"
#include "../stream_startup_diagnostics.hpp"
#include "stream/RemoteCandidatePolicy.hpp"
#include "internal.hpp"

#include <jansson.h>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

using namespace opennow::webrtc::internal;


namespace
{

std::string ReplaceAll(std::string value, const std::string& from, const std::string& to)
{
    size_t pos = 0;
    while ((pos = value.find(from, pos)) != std::string::npos) {
        value.replace(pos, from.size(), to);
        pos += to.size();
    }
    return value;
}

std::vector<std::string> SplitSdpLines(const std::string& sdp)
{
    std::vector<std::string> lines;
    size_t start = 0;

    while (start < sdp.size()) {
        size_t end = sdp.find("\r\n", start);
        if (end == std::string::npos)
            end = sdp.find('\n', start);

        if (end == std::string::npos) {
            lines.push_back(sdp.substr(start));
            break;
        }

        lines.push_back(sdp.substr(start, end - start));
        start = end + (sdp[end] == '\r' && end + 1 < sdp.size() && sdp[end + 1] == '\n' ? 2 : 1);
    }

    return lines;
}

std::string JoinSdpLines(const std::vector<std::string>& lines)
{
    std::string result;
    for (const auto& line : lines) {
        result += line;
        result += "\r\n";
    }
    return result;
}

bool StartsWithString(const std::string& value, const std::string& prefix)
{
    return value.rfind(prefix, 0) == 0;
}


int ParseIntegerAttribute(const std::string& sdp, const std::string& attribute, int fallback)
{
    const std::string prefix = "a=" + attribute + ":";
    for (const auto& line : SplitSdpLines(sdp)) {
        if (!StartsWithString(line, prefix))
            continue;

        const std::string raw = line.substr(prefix.size());
        char* end = nullptr;
        long value = 0;
        if (raw.rfind("0x", 0) == 0 || raw.rfind("0X", 0) == 0)
            value = std::strtol(raw.c_str() + 2, &end, 16);
        else
            value = std::strtol(raw.c_str(), &end, 10);

        if (end != raw.c_str())
            return static_cast<int>(value);
    }
    return fallback;
}

uint64_t ParseUint64Attribute(const std::string& sdp, const std::string& attribute, uint64_t fallback)
{
    const std::string prefix = "a=" + attribute + ":";
    for (const auto& line : SplitSdpLines(sdp)) {
        if (!StartsWithString(line, prefix))
            continue;

        const std::string raw = line.substr(prefix.size());
        char* end = nullptr;
        unsigned long long value = 0;
        if (raw.rfind("0x", 0) == 0 || raw.rfind("0X", 0) == 0)
            value = std::strtoull(raw.c_str() + 2, &end, 16);
        else
            value = std::strtoull(raw.c_str(), &end, 10);

        if (end != raw.c_str())
            return static_cast<uint64_t>(value);
    }
    return fallback;
}

opennow::webrtc::RiInputCapabilities ParseRiInputCapabilities(const std::string& offer_sdp)
{
    opennow::webrtc::RiInputCapabilities caps;
    const int threshold = ParseIntegerAttribute(offer_sdp, "ri.partialReliableThresholdMs", caps.partial_reliable_threshold_ms);
    if (threshold > 0)
        caps.partial_reliable_threshold_ms = std::max(1, std::min(5000, threshold));
    caps.hid_device_mask = static_cast<uint32_t>(ParseUint64Attribute(
        offer_sdp, "ri.hidDeviceMask", caps.hid_device_mask));
    caps.partial_reliable_gamepad_mask = static_cast<uint32_t>(ParseUint64Attribute(
        offer_sdp, "ri.enablePartiallyReliableTransferGamepad", caps.partial_reliable_gamepad_mask));
    caps.partial_reliable_hid_mask = ParseUint64Attribute(
        offer_sdp, "ri.enablePartiallyReliableTransferHid", caps.partial_reliable_hid_mask);
    const uint64_t mic_ssrc = ParseUint64Attribute(offer_sdp, "mic.micSsrcConfig.senderSsrc", caps.mic_sender_ssrc);
    if (mic_ssrc > 0 && mic_ssrc <= 0xffffffffull)
        caps.mic_sender_ssrc = static_cast<uint32_t>(mic_ssrc);
    const int mic_fs = ParseIntegerAttribute(offer_sdp, "mic.frameSize", caps.mic_frame_size_ms);
    if (mic_fs == 10 || mic_fs == 20)
        caps.mic_frame_size_ms = mic_fs;
    const int mic_br = ParseIntegerAttribute(offer_sdp, "mic.bitrate", caps.mic_bitrate);
    if (mic_br >= 8000 && mic_br <= 128000)
        caps.mic_bitrate = mic_br;
    const int mic_mode = ParseIntegerAttribute(offer_sdp, "mic.opusEncoderMode", caps.mic_opus_encoder_mode);
    if (mic_mode > 0)
        caps.mic_opus_encoder_mode = mic_mode;
    return caps;
}

int ExtractRtpmapPayloadType(const std::string& line, const char* codec)
{
    constexpr const char* prefix = "a=rtpmap:";
    if (!StartsWith(line, prefix))
        return 0;

    const size_t pt_start = std::strlen(prefix);
    const size_t space = line.find(' ', pt_start);
    if (space == std::string::npos)
        return 0;

    const std::string codec_prefix = std::string(codec) + "/";
    const std::string codec_value = line.substr(space + 1);
    if (!StartsWithString(codec_value, codec_prefix))
        return 0;

    char* end = nullptr;
    long pt = std::strtol(line.c_str() + pt_start, &end, 10);
    if (pt <= 0 || pt > 127)
        return 0;

    return static_cast<int>(pt);
}

std::string FindFmtpForPayload(const std::vector<std::string>& lines, int payload_type)
{
    const std::string prefix = "a=fmtp:" + std::to_string(payload_type);
    for (const auto& line : lines) {
        if (StartsWithString(line, prefix))
            return line;
    }
    return "";
}

std::vector<std::string> FindRtcpFbForPayload(const std::vector<std::string>& lines, int payload_type)
{
    // v1.17: conservar goog-remb y ccm fir ademas de nack/pli (sin introducir transport-cc)
    // para que NVIDIA acepte y obedezca nuestros paquetes RTCP REMB de 25-35 Mbps.
    std::vector<std::string> feedback;
    const std::string prefix = "a=rtcp-fb:" + std::to_string(payload_type) + " ";
    for (const auto& line : lines) {
        if (line == prefix + "nack" ||
            line == prefix + "nack pli" ||
            line == prefix + "ccm fir" ||
            line == prefix + "goog-remb" ||
            line == prefix + "transport-cc") {
            if (std::find(feedback.begin(), feedback.end(), line) == feedback.end())
                feedback.push_back(line);
        }
    }
    return feedback;
}

int SelectOfferH264PayloadType(const std::string& offer_sdp)
{
    const std::vector<std::string> lines = SplitSdpLines(offer_sdp);
    std::vector<int> h264_payloads;
    bool in_video = false;

    for (const auto& line : lines) {
        if (StartsWith(line, "m="))
            in_video = StartsWith(line, "m=video");

        if (!in_video)
            continue;

        int pt = ExtractRtpmapPayloadType(line, "H264");
        if (pt > 0)
            h264_payloads.push_back(pt);
    }

    for (int pt : h264_payloads) {
        const std::string fmtp = FindFmtpForPayload(lines, pt);
        if (fmtp.find("packetization-mode=1") != std::string::npos)
            return pt;
    }

    return h264_payloads.empty() ? 96 : h264_payloads.front();
}

int ExtractOfferMediaPort(const std::string& offer_sdp, const char* media_name)
{
    const std::string prefix = std::string("m=") + media_name + " ";
    for (const auto& line : SplitSdpLines(offer_sdp)) {
        if (!StartsWithString(line, prefix))
            continue;

        const size_t port_start = prefix.size();
        const size_t port_end = line.find(' ', port_start);
        const std::string port_text = line.substr(
            port_start,
            port_end == std::string::npos ? std::string::npos : port_end - port_start);

        char* end = nullptr;
        const long port = std::strtol(port_text.c_str(), &end, 10);
        if (end != port_text.c_str() && port > 0 && port <= 65535)
            return static_cast<int>(port);
    }

    return 0;
}

int CountSdpLinesWithPrefix(const std::string& sdp, const std::string& prefix)
{
    int count = 0;
    for (const auto& line : SplitSdpLines(sdp)) {
        if (StartsWithString(line, prefix))
            ++count;
    }
    return count;
}


std::string MediaKindFromMLine(const std::string& line)
{
    if (StartsWithString(line, "m=audio "))
        return "audio";
    if (StartsWithString(line, "m=video "))
        return "video";
    if (StartsWithString(line, "m=application "))
        return "application";
    return "";
}

// v1.26.0: Sonda de diagnostico de audio/microfono sobre la oferta SDP de NVIDIA
// (preparacion para captura de microfono en v1.26.1; no altera la negociacion).
std::string SummarizeMicOfferProbe(const std::string& raw_offer_sdp, const std::string& nvst_offer_sdp)
{
    int audio_sections = 0;
    std::string audio_summary;
    bool in_audio = false;
    for (const auto& line : SplitSdpLines(raw_offer_sdp)) {
        if (StartsWithString(line, "m=")) {
            in_audio = StartsWithString(line, "m=audio ");
            if (in_audio) {
                ++audio_sections;
                if (!audio_summary.empty()) audio_summary += " | ";
                audio_summary += line;
            }
            continue;
        }
        if (!in_audio) continue;
        if (line == "a=sendrecv" || line == "a=sendonly" || line == "a=recvonly" || line == "a=inactive" ||
            StartsWithString(line, "a=mid:") || StartsWithString(line, "a=msid:") ||
            StartsWithString(line, "a=rtpmap:")) {
            audio_summary += ";";
            audio_summary += line;
        }
    }
    bool nvst_has_mic = false;
    std::string nvst_mic_lines;
    bool in_nvst_mic = false;
    for (const auto& line : SplitSdpLines(nvst_offer_sdp)) {
        if (StartsWithString(line, "m=")) {
            in_nvst_mic = StartsWithString(line, "m=mic");
            if (in_nvst_mic) {
                nvst_has_mic = true;
                if (!nvst_mic_lines.empty()) nvst_mic_lines += " | ";
                nvst_mic_lines += line;
            }
            continue;
        }
        if (in_nvst_mic && (StartsWithString(line, "a=msid:") || StartsWithString(line, "a=mic") ||
                            StartsWithString(line, "a=audio"))) {
            nvst_mic_lines += ";";
            nvst_mic_lines += line;
        }
    }
    std::string out = "audioSections=" + std::to_string(audio_sections) +
                      " nvstMic=" + std::string(nvst_has_mic ? "1" : "0");
    if (!audio_summary.empty()) {
        if (audio_summary.size() > 260) audio_summary.resize(260);
        out += " offerAudio=[" + audio_summary + "]";
    }
    if (!nvst_mic_lines.empty()) {
        if (nvst_mic_lines.size() > 160) nvst_mic_lines.resize(160);
        out += " nvstMicLines=[" + nvst_mic_lines + "]";
    }
    return out;
}

// v1.26.4: Sonda dedicada de haptica/control/entrada en la oferta NVST de NVIDIA
// sin ruido de a=runtime.record* y con etiqueta de seccion (session/video/audio/mic/application).
std::string SummarizeNvstSectionsProbe(const std::string& nvst_offer_sdp)
{
    std::string out;
    std::string cur = "session";
    int cur_lines = 0;
    auto flush = [&]() {
        if (!out.empty()) out += " | ";
        out += cur + "(" + std::to_string(cur_lines) + ")";
    };
    for (const auto& line : SplitSdpLines(nvst_offer_sdp)) {
        if (StartsWithString(line, "m=")) {
            flush();
            cur = line;
            if (cur.size() > 36) cur.resize(36);
            cur_lines = 0;
        } else {
            ++cur_lines;
        }
    }
    flush();
    return out;
}

void DumpOfferSdpToDisk(const char* path, const std::string& content)
{
    if (!path || content.empty()) return;
    FILE* f = std::fopen(path, "wb");
    if (!f) return;
    (void)std::fwrite(content.data(), 1, content.size(), f);
    std::fclose(f);
}

std::string SummarizeInputOfferProbe(const std::string& nvst_offer_sdp)
{
    std::string found;
    int count = 0;
    std::string cur_sec = "session";
    for (const auto& line : SplitSdpLines(nvst_offer_sdp)) {
        if (StartsWithString(line, "m=")) {
            const std::string mk = MediaKindFromMLine(line);
            cur_sec = mk.empty() ? "other" : mk;
            continue;
        }
        std::string lower = line;
        for (char& ch : lower) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
        }
        const bool interesting =
            lower.find("haptic") != std::string::npos ||
            lower.find("rumble") != std::string::npos ||
            lower.find("vibrat") != std::string::npos ||
            lower.find("forcefeedback") != std::string::npos ||
            lower.find("gamepad") != std::string::npos ||
            lower.find("controller") != std::string::npos ||
            lower.find("hid") != std::string::npos ||
            StartsWithString(line, "a=ri.");
        if (!interesting) continue;
        ++count;
        if (found.size() < 1100) {
            if (!found.empty()) found += " | ";
            found += cur_sec + ":" + line;
        }
    }
    return "lines=" + std::to_string(count) + " [" + found + "]";
}

struct OfferMediaSpec {
    std::string media;
    std::string mid;
    std::string direction;
    std::string opus_fmtp;
    bool is_mic = false;
};

std::vector<OfferMediaSpec> ExtractOfferMediaSpecs(const std::string& offer_sdp)
{
    std::vector<OfferMediaSpec> specs;
    for (const auto& line : SplitSdpLines(offer_sdp)) {
        if (StartsWithString(line, "m=")) {
            const std::string media = MediaKindFromMLine(line);
            if (!media.empty()) {
                OfferMediaSpec spec{};
                spec.media = media;
                specs.push_back(std::move(spec));
            }
            continue;
        }
        if (specs.empty()) continue;
        auto& cur = specs.back();
        if (StartsWithString(line, "a=mid:")) {
            cur.mid = line.substr(std::strlen("a=mid:"));
        } else if (line == "a=sendonly" || line == "a=recvonly" ||
                   line == "a=sendrecv" || line == "a=inactive") {
            cur.direction = line;
        } else if (cur.media == "audio" && StartsWithString(line, "a=fmtp:111 ")) {
            cur.opus_fmtp = line;
        } else if (cur.media == "audio" && StartsWithString(line, "a=msid:") &&
                   line.find("mic") != std::string::npos) {
            cur.is_mic = true;
        }
    }
    int audio_seen = 0;
    for (auto& spec : specs) {
        if (spec.media == "audio") {
            if (audio_seen > 0 && (spec.direction == "a=recvonly" || spec.direction == "a=sendrecv")) {
                spec.is_mic = true;
            }
            ++audio_seen;
        }
    }
    return specs;
}

std::string ExtractOfferBundleGroup(const std::string& offer_sdp)
{
    for (const auto& line : SplitSdpLines(offer_sdp)) {
        if (StartsWithString(line, "a=group:BUNDLE "))
            return line;
    }
    return "";
}

struct SdpMediaSection {
    std::string media;
    bool is_mic = false;
    std::vector<std::string> lines;
};

std::string AlignAnswerSdpToOffer(const std::string& answer_sdp, const std::string& offer_sdp)
{
    std::vector<std::string> session_lines;
    std::vector<SdpMediaSection> sections;
    std::vector<std::string> candidates;
    std::set<std::string> seen_candidates;

    for (const auto& line : SplitSdpLines(answer_sdp)) {
        if (StartsWithString(line, "m=")) {
            SdpMediaSection sec{};
            sec.media = MediaKindFromMLine(line);
            sec.lines.push_back(line);
            sections.push_back(std::move(sec));
            continue;
        }

        if (StartsWithString(line, "a=candidate:")) {
            if (seen_candidates.insert(line).second)
                candidates.push_back(line);
            continue;
        }

        if (sections.empty()) {
            session_lines.push_back(line);
        } else {
            if (line == "a=mid:__p4n_mic__" ||
                (StartsWithString(line, "a=msid:") && line.find("p4n_mic") != std::string::npos)) {
                sections.back().is_mic = true;
            }
            sections.back().lines.push_back(line);
        }
    }

    const std::string offer_bundle = ExtractOfferBundleGroup(offer_sdp);
    bool bundle_replaced = false;
    for (auto& line : session_lines) {
        if (!offer_bundle.empty() && StartsWithString(line, "a=group:BUNDLE ")) {
            line = offer_bundle;
            bundle_replaced = true;
        }
    }
    if (!offer_bundle.empty() && !bundle_replaced)
        session_lines.push_back(offer_bundle);

    const std::vector<OfferMediaSpec> offer_specs = ExtractOfferMediaSpecs(offer_sdp);
    std::vector<SdpMediaSection> ordered;
    std::vector<bool> used(sections.size(), false);
    for (const auto& spec : offer_specs) {
        int matched = -1;
        for (size_t i = 0; i < sections.size(); ++i) {
            if (!used[i] && sections[i].media == spec.media && sections[i].is_mic == spec.is_mic) {
                matched = static_cast<int>(i);
                break;
            }
        }
        if (matched < 0) {
            for (size_t i = 0; i < sections.size(); ++i) {
                if (!used[i] && sections[i].media == spec.media) {
                    matched = static_cast<int>(i);
                    break;
                }
            }
        }
        if (matched >= 0) {
            used[static_cast<size_t>(matched)] = true;
            SdpMediaSection sec = sections[static_cast<size_t>(matched)];
            if (!spec.mid.empty()) {
                bool mid_replaced = false;
                for (auto& line : sec.lines) {
                    if (StartsWithString(line, "a=mid:")) {
                        line = "a=mid:" + spec.mid;
                        mid_replaced = true;
                        break;
                    }
                }
                if (!mid_replaced && sec.lines.size() > 1)
                    sec.lines.insert(sec.lines.begin() + 1, "a=mid:" + spec.mid);
            }
            ordered.push_back(std::move(sec));
        }
    }
    for (size_t i = 0; i < sections.size(); ++i) {
        if (!used[i])
            ordered.push_back(sections[i]);
    }

    if (!ordered.empty() && !candidates.empty()) {
        auto& first_section = ordered.front().lines;
        first_section.insert(first_section.end(), candidates.begin(), candidates.end());
    }

    std::vector<std::string> out = session_lines;
    for (const auto& section : ordered)
        out.insert(out.end(), section.lines.begin(), section.lines.end());
    return JoinSdpLines(out);
}

std::string AdaptAnswerSdpToOffer(
    const std::string& answer_sdp,
    const std::string& offer_sdp,
    const opennow::StreamSettings& settings,
    uint32_t mic_ssrc = 5u,
    int mic_ptime_ms = 10)
{
    const int h264_payload_type = SelectOfferH264PayloadType(offer_sdp);
    const std::vector<std::string> offer_lines = SplitSdpLines(offer_sdp);
    const std::string offer_h264_fmtp = FindFmtpForPayload(offer_lines, h264_payload_type);
    std::string offer_twcc_extmap;
    uint8_t offer_twcc_ext_id = 0;
    {
        bool in_vid = false;
        for (const auto& line : offer_lines) {
            if (StartsWith(line, "m=")) { in_vid = StartsWith(line, "m=video"); continue; }
            if (in_vid && StartsWithString(line, "a=extmap:") &&
                line.find("transport-wide-cc-extensions") != std::string::npos) {
                offer_twcc_extmap = line;
                const int parsed_id = std::atoi(line.c_str() + 9);
                if (parsed_id >= 1 && parsed_id <= 14) offer_twcc_ext_id = static_cast<uint8_t>(parsed_id);
                break;
            }
        }
    }
    const std::vector<std::string> offer_h264_feedback = FindRtcpFbForPayload(offer_lines, h264_payload_type);
    std::string offer_audio_red_rtpmap;
    std::string offer_audio_red_fmtp;
    bool offer_in_audio = false;
    for (const auto& line : offer_lines) {
        if (StartsWith(line, "m=")) {
            offer_in_audio = StartsWith(line, "m=audio");
            continue;
        }
        if (!offer_in_audio)
            continue;
        if (StartsWithString(line, "a=rtpmap:63 ") &&
            (line.find("red/48000") != std::string::npos ||
             line.find("RED/48000") != std::string::npos)) {
            offer_audio_red_rtpmap = line;
        } else if (StartsWithString(line, "a=fmtp:63 ")) {
            offer_audio_red_fmtp = line;
        }
    }
    std::vector<std::string> lines = SplitSdpLines(answer_sdp);
    std::vector<std::string> out;
    bool in_video = false;
    bool in_audio = false;
    bool video_bitrate_added = false;
    bool video_feedback_added = false;
    bool audio_red_added = false;

    const std::vector<OfferMediaSpec> offer_specs = ExtractOfferMediaSpecs(offer_sdp);
    bool offer_has_mic_audio = false;
    std::string offer_mic_mid;
    std::string offer_mic_opus_fmtp;
    for (const auto& spec : offer_specs) {
        if (spec.media == "audio" && spec.is_mic) {
            offer_has_mic_audio = true;
            offer_mic_mid = spec.mid;
            offer_mic_opus_fmtp = spec.opus_fmtp;
            break;
        }
    }

    const std::string payload = std::to_string(h264_payload_type);
    // v1.26.0: declarar techo b=AS + b=TIAS sin fijar x-google-min-bitrate ni
    // x-google-start-bitrate altos, para que REMB pueda bajar hasta 3 Mbps bajo congestion.
    const int target_max_kbps = settings.bitrate_kbps > 0 ? settings.bitrate_kbps : 35000;
    const uint64_t target_tias_bps = static_cast<uint64_t>(target_max_kbps) * 1000ull;

    for (const auto& line : lines) {
        if (!in_video && !in_audio && offer_has_mic_audio && StartsWith(line, "a=msid-semantic:")) {
            out.push_back("a=msid-semantic: WMS p4n_mic_stream");
            continue;
        }
        if (StartsWith(line, "m=")) {
            in_video = StartsWith(line, "m=video");
            in_audio = StartsWith(line, "m=audio");
            if (in_video) {
                out.push_back("m=video 9 UDP/TLS/RTP/SAVPF " + payload);
                continue;
            } else if (in_audio) {
                out.push_back(offer_audio_red_rtpmap.empty()
                    ? "m=audio 9 UDP/TLS/RTP/SAVPF 111"
                    : "m=audio 9 UDP/TLS/RTP/SAVPF 111 63");
                continue;
            } else if (StartsWith(line, "m=application")) {
                out.push_back("m=application 9 UDP/DTLS/SCTP webrtc-datachannel");
                continue;
            }
        }

        if (in_audio && !audio_red_added && StartsWith(line, "a=rtpmap:111")) {
            out.push_back(line);
            if (!offer_audio_red_rtpmap.empty()) {
                out.push_back(offer_audio_red_rtpmap);
                if (!offer_audio_red_fmtp.empty())
                    out.push_back(offer_audio_red_fmtp);
            }
            audio_red_added = true;
            continue;
        }

        if (in_video && StartsWith(line, "c=IN ")) {
            out.push_back(line);
            out.push_back("b=AS:" + std::to_string(target_max_kbps));
            out.push_back("b=TIAS:" + std::to_string(target_tias_bps));
            video_bitrate_added = true;
            continue;
        }

        if (in_video && StartsWith(line, "a=rtcp-fb:96")) {
            if (!video_feedback_added) {
                const std::string remb_line = "a=rtcp-fb:" + payload + " goog-remb";
                bool has_remb = false;
                if (!offer_h264_feedback.empty()) {
                    for (const auto& feedback : offer_h264_feedback) {
                        out.push_back(feedback);
                        if (feedback == remb_line)
                            has_remb = true;
                    }
                } else {
                    out.push_back("a=rtcp-fb:" + payload + " nack");
                    out.push_back("a=rtcp-fb:" + payload + " nack pli");
                }
                if (!has_remb)
                    out.push_back(remb_line);
                if (offer_twcc_ext_id > 0 && !offer_twcc_extmap.empty()) {
                    const std::string twcc_fb = "a=rtcp-fb:" + payload + " transport-cc";
                    if (std::find(offer_h264_feedback.begin(), offer_h264_feedback.end(), twcc_fb) == offer_h264_feedback.end())
                        out.push_back(twcc_fb);
                    out.push_back(offer_twcc_extmap);
                }
                video_feedback_added = true;
            }
            continue;
        }

        if (in_video && StartsWith(line, "a=fmtp:96")) {
            if (!offer_h264_fmtp.empty())
                out.push_back(offer_h264_fmtp);
            else
                out.push_back("a=fmtp:" + payload + " level-asymmetry-allowed=1;packetization-mode=1;profile-level-id=42e01f");
            continue;
        }

        if (in_video && StartsWith(line, "a=rtpmap:96")) {
            out.push_back("a=rtpmap:" + payload + " H264/90000");
            continue;
        }

        if (in_video && StartsWith(line, "a=ssrc:"))
            continue;

        if (in_video && StartsWith(line, "a=sendrecv")) {
            out.push_back("a=recvonly");
            continue;
        }

        // v1.26.2: Cuando NVIDIA ofrece pista dedicada de microfono (m=audio mid:3 recvonly),
        // la primera pista m=audio (mid:0) queda en recvonly puro (sin ssrc:6) y ssrc:6 se
        // asigna en exclusiva a la pista ascendente de microfono.
        if (in_audio && offer_has_mic_audio) {
            if (StartsWith(line, "a=ssrc:"))
                continue;
            if (StartsWith(line, "a=sendrecv")) {
                out.push_back("a=recvonly");
                continue;
            }
        }

        out.push_back(line);
    }

    if (offer_has_mic_audio) {
        const std::string ssrc_str = std::to_string(mic_ssrc != 0 ? mic_ssrc : 5u);
        const std::string ptime_str = std::to_string(mic_ptime_ms > 0 ? mic_ptime_ms : 10);
        out.push_back("m=audio 9 UDP/TLS/RTP/SAVPF 111");
        out.push_back("c=IN IP4 0.0.0.0");
        out.push_back("a=rtpmap:111 opus/48000/2");
        out.push_back(!offer_mic_opus_fmtp.empty()
                          ? offer_mic_opus_fmtp
                          : "a=fmtp:111 minptime=10;useinbandfec=1");
        out.push_back("a=ptime:" + ptime_str);
        out.push_back("a=sendonly");
        out.push_back("a=mid:__p4n_mic__");
        out.push_back("a=rtcp-mux");
        out.push_back("a=rtcp-rsize");
        out.push_back("a=msid:p4n_mic_stream p4n_mic_track");
        out.push_back("a=ssrc:" + ssrc_str + " cname:webrtc-opus");
        out.push_back("a=ssrc:" + ssrc_str + " msid:p4n_mic_stream p4n_mic_track");
        const std::string mic_det = "negotiated=1 mid=" +
            (offer_mic_mid.empty() ? std::string("?") : offer_mic_mid) +
            " ssrc=" + ssrc_str + " ptime=" + ptime_str + " pt=111";
        opennow::LogAppLifecycleEvent("MIC_SDP_ANSWER", mic_det.c_str());
    }

    if (!video_bitrate_added) {
        for (size_t i = 0; i < out.size(); ++i) {
            if (StartsWith(out[i], "m=video")) {
                out.insert(out.begin() + static_cast<long>(i + 1), "b=TIAS:" + std::to_string(target_tias_bps));
                out.insert(out.begin() + static_cast<long>(i + 1), "b=AS:" + std::to_string(target_max_kbps));
                break;
            }
        }
    }

    return AlignAnswerSdpToOffer(JoinSdpLines(out), offer_sdp);
}

std::string ExtractSdpValue(const std::string& sdp, const std::string& prefix)
{
    for (const auto& line : SplitSdpLines(sdp)) {
        if (StartsWithString(line, prefix))
            return line.substr(prefix.size());
    }
    return "";
}

int ExtractNvstIntValue(const std::string& nvst_sdp, const std::string& prefix)
{
    for (const auto& line : SplitSdpLines(nvst_sdp)) {
        if (!StartsWithString(line, prefix))
            continue;

        const std::string value = line.substr(prefix.size());
        char* end = nullptr;
        const long parsed = std::strtol(value.c_str(), &end, 10);
        if (end != value.c_str() && parsed > 0 && parsed <= 65535)
            return static_cast<int>(parsed);
    }
    return 0;
}

std::string ExtractSignalingHost(const std::string& url)
{
    size_t start = url.find("://");
    start = start == std::string::npos ? 0 : start + 3;

    size_t end = url.find('/', start);
    std::string host_port = url.substr(start, end == std::string::npos ? std::string::npos : end - start);

    const size_t at = host_port.rfind('@');
    if (at != std::string::npos)
        host_port.erase(0, at + 1);

    if (!host_port.empty() && host_port.front() == '[') {
        const size_t close = host_port.find(']');
        return close == std::string::npos ? host_port : host_port.substr(1, close - 1);
    }

    const size_t colon = host_port.find(':');
    return colon == std::string::npos ? host_port : host_port.substr(0, colon);
}

std::string DottedIpv4FromGfnHost(const std::string& host)
{
    int octets[4] = {-1, -1, -1, -1};
    size_t pos = 0;

    for (int i = 0; i < 4; ++i) {
        if (pos >= host.size() || !std::isdigit(static_cast<unsigned char>(host[pos])))
            return "";

        int value = 0;
        while (pos < host.size() && std::isdigit(static_cast<unsigned char>(host[pos]))) {
            value = value * 10 + (host[pos] - '0');
            ++pos;
        }

        if (value < 0 || value > 255)
            return "";

        octets[i] = value;
        if (i < 3) {
            if (pos >= host.size() || host[pos] != '-')
                return "";
            ++pos;
        }
    }

    return std::to_string(octets[0]) + "." + std::to_string(octets[1]) + "." +
           std::to_string(octets[2]) + "." + std::to_string(octets[3]);
}

std::string NormalizeGfnMediaIp(const std::string& host)
{
    std::string media_ip = DottedIpv4FromGfnHost(host);
    return media_ip.empty() ? host : media_ip;
}

std::string PrepareGfnOfferSdp(
    std::string sdp,
    const std::string& signaling_url,
    const std::string& media_ip_hint,
    [[maybe_unused]] int media_port_hint)
{
    std::string media_ip = NormalizeGfnMediaIp(media_ip_hint);

    if (media_ip.empty()) {
        const std::string host = ExtractSignalingHost(signaling_url);
        media_ip = NormalizeGfnMediaIp(host);
    }

    if (!media_ip.empty())
        sdp = ReplaceAll(std::move(sdp), "0.0.0.0", media_ip);

    return sdp;
}

std::string BuildManualMediaCandidate(
    const std::string& signaling_url,
    const std::string& media_ip_hint,
    int media_port_hint,
    int foundation)
{
    std::string media_ip = NormalizeGfnMediaIp(media_ip_hint);
    if (media_ip.empty()) {
        const std::string host = ExtractSignalingHost(signaling_url);
        media_ip = NormalizeGfnMediaIp(host);
    }

    if (media_ip.empty() || media_port_hint <= 0)
        return "";

    return "a=candidate:" + std::to_string(foundation) + " 1 UDP 100000000 " + media_ip + " " +
        std::to_string(media_port_hint) + " typ host";
}


} // namespace

namespace opennow::webrtc::internal
{

extern "C" {
    void on_ice_candidate_cb(char* sdp_text, void* userdata) {
        if (userdata && sdp_text) {
            static_cast<WebRtcSession*>(userdata)->on_ice_candidate(std::string(sdp_text));
        }
    }

    void on_peer_state_change_cb(PeerConnectionState state, void* userdata) {
        if (userdata) {
            static_cast<WebRtcSession*>(userdata)->on_peer_state_change(state);
        }
    }

    void on_datachannel_message_cb(char* msg, size_t len, void* userdata, uint16_t sid) {
        if (userdata) {
            static_cast<WebRtcSession*>(userdata)->on_datachannel_message(msg, len, sid);
        }
    }

    void on_datachannel_open_cb(void* userdata) {
        if (userdata) {
            static_cast<WebRtcSession*>(userdata)->on_datachannel_open();
        }
    }

    void on_datachannel_close_cb(void* userdata) {
        if (userdata) {
            static_cast<WebRtcSession*>(userdata)->on_datachannel_close();
        }
    }

    void on_video_packet_cb(const PeerVideoPacket* packet, void* userdata) {
        if (userdata && packet)
            static_cast<WebRtcSession*>(userdata)->on_video_packet(*packet);
    }

    void on_audio_packet_cb(const PeerAudioPacket* packet, void* userdata) {
        if (userdata && packet)
            static_cast<WebRtcSession*>(userdata)->on_audio_packet(*packet);
    }

    void on_rtp_sender_report_cb(uint32_t ssrc, uint64_t ntp_us,
                                        uint32_t rtp_timestamp, void* userdata) {
        if (userdata)
            static_cast<WebRtcSession*>(userdata)->on_rtp_sender_report(ssrc, ntp_us, rtp_timestamp);
    }
}

} // namespace opennow::webrtc::internal

void WebRtcSession::handle_signaling_message(const std::string& msg) {
    signaling_rx_count_++;
    const std::string compact_message = opennow::webrtc::CompactSignalingMessage(msg);
    AppendStreamLog(compact_message);
    AppendTraceLog(compact_message);

    if (last_messages_.size() >= 3) {
        last_messages_.erase(last_messages_.begin());
    }
    last_messages_.push_back(compact_message);

    json_error_t error;
    json_t* root = json_loads(msg.c_str(), 0, &error);
    if (!root) return;

    json_t* peer_info = json_object_get(root, "peer_info");
    if (peer_info && json_is_object(peer_info)) {
        const char* name = json_string_value(json_object_get(peer_info, "name"));
        json_t* id = json_object_get(peer_info, "id");
        if (name && peer_name_ == name && json_is_integer(id)) {
            peer_id_ = static_cast<int>(json_integer_value(id));
            current_state_ = "Signaling peer id assigned";
        }
    }

    json_t* ackid = json_object_get(root, "ackid");
    if (ackid && json_is_integer(ackid)) {
        bool should_ack = true;
        if (peer_info && json_is_object(peer_info)) {
            json_t* id = json_object_get(peer_info, "id");
            should_ack = !json_is_integer(id) || static_cast<int>(json_integer_value(id)) != peer_id_;
        }
        if (should_ack) {
            json_t* ack = json_object();
            json_object_set_new(ack, "ack", json_integer(json_integer_value(ackid)));
            char* dump = json_dumps(ack, 0);
            if (dump) {
                signaling_client_->send_message(std::string(dump));
                free(dump);
            }
            json_decref(ack);
        }
    }

    if (json_object_get(root, "hb")) {
        heartbeat_rx_count_++;
        json_t* heartbeat = json_object();
        json_object_set_new(heartbeat, "hb", json_integer(1));
        char* dump = json_dumps(heartbeat, 0);
        if (dump) {
            heartbeat_tx_count_++;
            AppendStreamLog("TX " + std::string(dump));
            signaling_client_->send_message(std::string(dump));
            free(dump);
        }
        json_decref(heartbeat);
        json_decref(root);
        return;
    }

    json_t* peer_msg = json_object_get(root, "peer_msg");
    if (peer_msg && json_is_object(peer_msg)) {
        json_t* from = json_object_get(peer_msg, "from");
        if (json_is_integer(from))
            remote_peer_id_ = static_cast<int>(json_integer_value(from));

        json_t* raw_payload = json_object_get(peer_msg, "msg");
        if (raw_payload && json_is_string(raw_payload)) {
            json_error_t payload_error;
            json_t* payload = json_loads(json_string_value(raw_payload), 0, &payload_error);
            if (payload) {
                json_t* type = json_object_get(payload, "type");
                if (type && json_is_string(type) && std::string(json_string_value(type)) == "offer") {
                    json_t* sdp = json_object_get(payload, "sdp");
                    if (sdp && json_is_string(sdp) && pc_) {
                        offer_received_ = true;
                        offer_count_++;
                        current_state_ = "Got offer, sending answer";
                        const std::string raw_offer_sdp = json_string_value(sdp);
                        AppendSdpSummary("RAW OFFER SDP", raw_offer_sdp);
                        const std::string offer_sdp =
                            PrepareGfnOfferSdp(raw_offer_sdp, signaling_url_, media_ip_, media_port_);
                        AppendSdpSummary("PREPARED OFFER SDP", offer_sdp);
                        json_t* nvst_offer = json_object_get(payload, "nvstSdp");
                        const std::string nvst_offer_sdp =
                            nvst_offer && json_is_string(nvst_offer) ? json_string_value(nvst_offer) : "";
                        if (!nvst_offer_sdp.empty())
                            AppendSdpSummary("OFFER NVST SDP", nvst_offer_sdp);
                        {
                            const std::string mic_probe = SummarizeMicOfferProbe(raw_offer_sdp, nvst_offer_sdp);
                            opennow::LogAppLifecycleEvent("MIC_SDP_PROBE", mic_probe.c_str());
                            const std::string input_probe = SummarizeInputOfferProbe(nvst_offer_sdp);
                            opennow::LogAppLifecycleEvent("INPUT_SDP_PROBE", input_probe.c_str());
                            const std::string sec_probe = SummarizeNvstSectionsProbe(nvst_offer_sdp);
                            opennow::LogAppLifecycleEvent("NVST_SECTIONS_PROBE", sec_probe.c_str());
#ifdef __ORBIS__
                            if (!nvst_offer_sdp.empty()) {
                                DumpOfferSdpToDisk("/data/p4ncloud/nvst_offer_dump.txt", nvst_offer_sdp);
                            }
                            if (!raw_offer_sdp.empty()) {
                                DumpOfferSdpToDisk("/data/p4ncloud/webrtc_offer_dump.txt", raw_offer_sdp);
                            }
#endif
                        }
                        server_ice_ufrag_ = ExtractSdpValue(offer_sdp, "a=ice-ufrag:");
                        // v1.26.5: Los atributos a=ri.* vienen en nvst_offer_sdp (40 KB), no en offer_sdp (3 KB).
                        const std::string& ri_source_sdp = !nvst_offer_sdp.empty() ? nvst_offer_sdp : offer_sdp;
                        const opennow::webrtc::RiInputCapabilities ri_caps =
                            ParseRiInputCapabilities(ri_source_sdp);
                        partial_reliable_threshold_ms_ = ri_caps.partial_reliable_threshold_ms;
                        const int offer_video_port = ExtractOfferMediaPort(offer_sdp, "video");
                        const int selected_h264_pt = SelectOfferH264PayloadType(offer_sdp);
                        AppendStreamLog("SDP offer received count=" + std::to_string(offer_count_) +
                                        " iceUfrag=" + server_ice_ufrag_ +
                                        " videoPort=" + std::to_string(offer_video_port) +
                                        " h264Pt=" + std::to_string(selected_h264_pt) +
                                        " remoteCandidates=" + std::to_string(CountSdpLinesWithPrefix(offer_sdp, "a=candidate:")) +
                                        " riThreshold=" + std::to_string(ri_caps.partial_reliable_threshold_ms) +
                                        " riGamepadMask=" + std::to_string(ri_caps.partial_reliable_gamepad_mask) +
                                        " riHidMask=" + std::to_string(ri_caps.hid_device_mask));
                        AppendInputLog("CAPS offer partialThresholdMs=" +
                                       std::to_string(ri_caps.partial_reliable_threshold_ms) +
                                       " gamepadMask=" + std::to_string(ri_caps.partial_reliable_gamepad_mask) +
                                       " hidMask=" + std::to_string(ri_caps.hid_device_mask) +
                                       " applicationMLine=" +
                                       std::to_string(offer_sdp.find("m=application") != std::string::npos ? 1 : 0));
                        peer_connection_set_remote_description(pc_, offer_sdp.c_str(), SDP_TYPE_OFFER);
                        remote_description_set_ = true;
                        const char* answer_sdp = peer_connection_create_answer(pc_);
                        if (answer_sdp) {
                            AppendSdpSummary("LIBPEER RAW ANSWER SDP", answer_sdp);
                            // v1.26.7: Sincronizar SSRC de subida (5) e incremento RTP (10ms=480) con la oferta NVST.
                            peer_connection_set_audio_tx_config(
                                pc_, ri_caps.mic_sender_ssrc,
                                static_cast<uint32_t>(ri_caps.mic_frame_size_ms * 48));
                            {
                                uint8_t twcc_id = 0;
                                bool in_vid = false;
                                for (const auto& l : SplitSdpLines(offer_sdp)) {
                                    if (StartsWith(l, "m=")) { in_vid = StartsWith(l, "m=video"); continue; }
                                    if (in_vid && StartsWithString(l, "a=extmap:") &&
                                        l.find("transport-wide-cc-extensions") != std::string::npos) {
                                        const int id = std::atoi(l.c_str() + 9);
                                        if (id >= 1 && id <= 14) twcc_id = static_cast<uint8_t>(id);
                                        break;
                                    }
                                }
                                peer_connection_set_twcc_ext_id(pc_, twcc_id);
                            }
                            const std::string adapted_answer_sdp = AdaptAnswerSdpToOffer(
                                answer_sdp, offer_sdp, settings_,
                                ri_caps.mic_sender_ssrc, ri_caps.mic_frame_size_ms);
                            const std::string nvst_sdp = opennow::webrtc::BuildNvstSdp(
                                adapted_answer_sdp, settings_, ri_caps);
                            AppendSdpSummary("ADAPTED ANSWER SDP", adapted_answer_sdp);
                            AppendSdpSummary("ANSWER NVST SDP", nvst_sdp);
                            AppendStreamLog("SDP answer created localUfrag=" +
                                            ExtractSdpValue(adapted_answer_sdp, "a=ice-ufrag:") +
                                            " localCandidates=" +
                                            std::to_string(CountSdpLinesWithPrefix(adapted_answer_sdp, "a=candidate:")) +
                                            " h264Pt=" + std::to_string(selected_h264_pt));
                            json_t* answer = json_object();
                            json_object_set_new(answer, "type", json_string("answer"));
                            json_object_set_new(answer, "sdp", json_string(adapted_answer_sdp.c_str()));
                            json_object_set_new(answer, "nvstSdp", json_string(nvst_sdp.c_str()));
                            send_peer_payload(answer);
                            answer_sent_ = true;
                            json_decref(answer);
                            flush_pending_local_candidates();
                            schedule_manual_media_candidates(offer_sdp, nvst_offer_sdp);
                        }
                    }
                } else {
                    json_t* candidate = json_object_get(payload, "candidate");
                    if (candidate && json_is_string(candidate) && pc_) {
                        std::string candidate_text = json_string_value(candidate);
                        if (candidate_text.rfind("a=candidate:", 0) != 0)
                            candidate_text = "a=" + candidate_text;
                        AppendStreamLog("REMOTE trickle-candidate " + candidate_text);
                        if (peer_connection_add_ice_candidate(pc_, candidate_text.data()) == 0) {
                            remote_trickle_received_ = true;
                            remote_ice_count_++;
                            current_state_ = "Got remote ICE";
                        } else {
                            current_state_ = "Remote ICE rejected";
                            AppendStreamLog("REMOTE trickle-candidate rejected " + candidate_text);
                        }
                    }
                }
                json_decref(payload);
            }
        }
    }
    json_decref(root);
}

void WebRtcSession::on_ice_candidate(const std::string& sdp) {
    if (!signaling_client_)
        return;

    if (sdp.find("v=0") != std::string::npos || sdp.find("m=") != std::string::npos) {
        queue_local_candidates_from_sdp(sdp);
        if (answer_sent_)
            flush_pending_local_candidates();
        return;
    }

    send_local_candidate(sdp);
}

void WebRtcSession::on_peer_state_change(PeerConnectionState state) {
    current_state_ = std::string("Peer ") + peer_connection_state_to_string(state);
    AppendStreamLog("PEER state " + std::string(peer_connection_state_to_string(state)));
    AppendInputLog("TRANSPORT peerState=" + std::string(peer_connection_state_to_string(state)));
    if (state == PEER_CONNECTION_COMPLETED && !peer_completed_seen_) {
        peer_terminal_.store(false, std::memory_order_release);
        peer_ever_completed_.store(true, std::memory_order_release);
        peer_terminal_kind_.store(
            static_cast<int>(opennow::PeerTerminalKind::None),
            std::memory_order_release);
        peer_completed_seen_ = true;
        peer_completed_at_ = std::chrono::steady_clock::now();
        AppendStreamLog("STREAM transport_completed waiting_for_first_video_packet");
    }
    if (state == PEER_CONNECTION_FAILED || state == PEER_CONNECTION_CLOSED || state == PEER_CONNECTION_DISCONNECTED) {
        peer_terminal_.store(true, std::memory_order_release);
        opennow::PeerTerminalKind terminal_kind = opennow::PeerTerminalKind::Closed;
        if (state == PEER_CONNECTION_FAILED)
            terminal_kind = opennow::PeerTerminalKind::Failed;
        else if (state == PEER_CONNECTION_DISCONNECTED)
            terminal_kind = opennow::PeerTerminalKind::Disconnected;
        peer_terminal_kind_.store(static_cast<int>(terminal_kind), std::memory_order_release);
        network_running_.store(false, std::memory_order_release);
        log_stream_summary("peer_state_terminal");
    }
}


void WebRtcSession::queue_local_candidates_from_sdp(const std::string& sdp) {
    for (const auto& line : SplitSdpLines(sdp)) {
        if (!StartsWithString(line, "a=candidate:"))
            continue;

        bool seen = false;
        for (const auto& candidate : pending_local_candidates_) {
            if (candidate == line) {
                seen = true;
                break;
            }
        }
        if (!seen) {
            pending_local_candidates_.push_back(line);
            AppendStreamLog("LOCAL queued-candidate " + line);
        }
    }
}

void WebRtcSession::send_local_candidate(const std::string& candidate_sdp) {
    if (!signaling_client_ || candidate_sdp.empty())
        return;

    std::string candidate = candidate_sdp;
    if (candidate.rfind("a=candidate:", 0) == 0)
        candidate.erase(0, 2);
    while (!candidate.empty() && (candidate.back() == '\r' || candidate.back() == '\n'))
        candidate.pop_back();

    json_t* req = json_object();
    json_object_set_new(req, "candidate", json_string(candidate.c_str()));
    json_object_set_new(req, "sdpMid", json_string("0"));
    json_object_set_new(req, "sdpMLineIndex", json_integer(0));
    AppendStreamLog("LOCAL trickle-candidate " + candidate);
    AppendTraceLog("LOCAL trickle-candidate mid=0 " + candidate);
    send_peer_payload(req);
    json_decref(req);
    local_ice_count_++;
}

void WebRtcSession::flush_pending_local_candidates() {
    if (!answer_sent_ || pending_local_candidates_.empty())
        return;

    std::vector<std::string> candidates;
    candidates.swap(pending_local_candidates_);
    for (const auto& candidate : candidates)
        send_local_candidate(candidate);
}

void WebRtcSession::schedule_manual_media_candidates(const std::string& offer_sdp, const std::string& nvst_sdp) {
    if (manual_candidate_added_)
        return;

    // CloudMatch can assign a per-session NVST port that differs from the
    // bundle ports advertised in the SDP. Prefer that endpoint: some bundle
    // ports answer ICE but never accept the DTLS media handshake.
    const std::vector<int> ports = opennow::stream::PrioritizeRemoteCandidatePorts(
        media_port_,
        {ExtractOfferMediaPort(offer_sdp, "video"),
         ExtractOfferMediaPort(offer_sdp, "audio"),
         ExtractOfferMediaPort(offer_sdp, "application"),
         ExtractNvstIntValue(nvst_sdp, "a=general.serverBundlePort:")});

    pending_manual_candidates_.clear();
    int foundation = 1;
    for (int port : ports) {
        std::string candidate = BuildManualMediaCandidate(signaling_url_, media_ip_, port, foundation++);
        if (!candidate.empty())
            pending_manual_candidates_.push_back(candidate);
    }

    if (pending_manual_candidates_.empty())
        return;

    // v1.16: esperar 3000 ms al candidato real trickle de NVIDIA (:5004) antes de inyectar
    // puertos manuales (47998/47999) para evitar fallos ICE en el primer intento.
    manual_candidate_due_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(3000);
    std::string port_list;
    for (int port : ports) {
        if (!port_list.empty())
            port_list += ",";
        port_list += std::to_string(port);
    }
    AppendStreamLog("LOCAL delayed-manual-candidates scheduled ufrag=" + server_ice_ufrag_ +
                    " ports=" + port_list +
                    " count=" + std::to_string(pending_manual_candidates_.size()));
}

void WebRtcSession::maybe_add_manual_media_candidate() {
    if (!pc_ || manual_candidate_added_ || pending_manual_candidates_.empty())
        return;

    const PeerConnectionState state = peer_connection_get_state(pc_);
    if (state == PEER_CONNECTION_COMPLETED || state == PEER_CONNECTION_CONNECTED) {
        pending_manual_candidates_.clear();
        return;
    }

    if (remote_trickle_received_) {
        pending_manual_candidates_.clear();
        manual_candidate_added_ = true;
        AppendStreamLog("LOCAL delayed-manual-candidates skipped reason=remote_trickle_received");
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    if (manual_candidate_due_.time_since_epoch().count() != 0 && now < manual_candidate_due_) {
        return;
    }

    // Prefer NVIDIA's trickled endpoint first. This fallback is intentionally
    // delayed so it does not block the real media candidate in libpeer.
    AppendStreamLog("LOCAL delayed-manual-candidates adding ufrag=" + server_ice_ufrag_ +
                    " remoteTrickle=" + std::to_string(remote_trickle_received_ ? 1 : 0) +
                    " count=" + std::to_string(pending_manual_candidates_.size()));
    int added = 0;
    for (auto& candidate : pending_manual_candidates_) {
        if (peer_connection_add_ice_candidate(pc_, candidate.data()) == 0) {
            added++;
            remote_ice_count_++;
            AppendStreamLog("LOCAL delayed-manual-candidate add-ok " + candidate);
        } else {
            AppendStreamLog("LOCAL delayed-manual-candidate rejected " + candidate);
        }
    }

    pending_manual_candidates_.clear();
    manual_candidate_added_ = true;
    if (added > 0) {
        current_state_ = "Added fallback ICE";
    } else {
        current_state_ = "Fallback ICE rejected";
    }
}
