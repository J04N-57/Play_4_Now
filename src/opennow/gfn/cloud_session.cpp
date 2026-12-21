#include "cloud_session_internal.hpp"

#include "../community_proxy_policy.hpp"
#include "../server_location_policy.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>
#include <vector>

namespace opennow
{
using namespace gfn::detail;
using namespace gfn::cloud_session;

namespace
{

std::string ExtractSessionAppId(json_t* sess)
{
    if (!sess || !json_is_object(sess))
        return {};
    json_t* req = json_object_get(sess, "sessionRequestData");
    if (req && json_is_object(req))
    {
        json_t* ext = json_object_get(req, "externalAppId");
        if (ext && json_is_string(ext) && json_string_value(ext)[0] != '\0')
            return json_string_value(ext);
        json_t* app = json_object_get(req, "appId");
        if (app && json_is_integer(app))
            return std::to_string(json_integer_value(app));
        if (app && json_is_string(app) && json_string_value(app)[0] != '\0')
            return json_string_value(app);
    }
    json_t* app = json_object_get(sess, "appId");
    if (app && json_is_integer(app))
        return std::to_string(json_integer_value(app));
    if (app && json_is_string(app))
        return json_string_value(app);
    return {};
}

bool ParseSessionObjectToInfo(json_t* sess, const std::string& fallback_base_url, SessionInfo& out)
{
    if (!sess || !json_is_object(sess))
        return false;
    json_t* s_id = json_object_get(sess, "sessionId");
    if (!s_id || !json_is_string(s_id) || json_string_value(s_id)[0] == '\0')
        return false;

    out = SessionInfo{};
    out.session_id = json_string_value(s_id);
    out.app_id = ExtractSessionAppId(sess);
    json_t* status = json_object_get(sess, "status");
    if (status)
        out.status = ParseSessionStatus(status);
    json_t* qp = json_object_get(sess, "queuePosition");
    if (qp && json_is_integer(qp))
        out.queue_position = static_cast<int>(json_integer_value(qp));
    ApplySeatSetupInfo(sess, out);
    ApplySessionNetworkInfo(sess, out);
    ApplyQueueAdInfo(sess, out);
    out.streaming_base_url = ResolveSessionControlBaseUrl(sess, fallback_base_url);
    if (out.streaming_base_url.empty())
        out.streaming_base_url = fallback_base_url;
    return true;
}

} // namespace

SessionInfo GfnClient::StartSession(AuthSession& session, const std::string& launch_app_id,
                                    const std::string& launch_store,
                                    const std::string& internal_title) const
{
    session = EnsureFreshSavedSession(session);
    std::string jwt_token = ResolveSessionJwt(session);
    const std::string device_id = GenerateDeviceId();
    const std::string sub_session_id = GenerateUuid();

    const StreamSettings stream_settings = LoadStreamSettings();
    const std::string proxy_url = community_proxy::EnabledUrl(stream_settings);
    std::string automatic_region_url;
    std::string automatic_region_trace;
    if (server_location::IsAutomatic(stream_settings.region))
    {
        try
        {
            std::vector<StreamRegion> regions = FetchStreamRegions(session);
            regions = MeasureStreamRegionLatencies(std::move(regions));
            automatic_region_url =
                server_location::SelectBestMeasuredRegionUrl(regions);

            const auto selected = std::find_if(
                regions.begin(), regions.end(),
                [&automatic_region_url](const StreamRegion& region) {
                    return server_location::NormalizeStreamingBaseUrl(region.url) ==
                        automatic_region_url;
                });
            if (selected != regions.end())
            {
                automatic_region_trace =
                    "Auto selected=" + selected->name +
                    " ping=" + std::to_string(selected->ping_ms) + "ms";
            }
            else
            {
                automatic_region_trace =
                    "Auto found no reachable regional endpoint; using provider fallback";
            }
        }
        catch (const std::exception& ex)
        {
            automatic_region_trace =
                "Auto region test failed; using provider fallback: " +
                std::string(ex.what());
        }
    }
    const std::string streaming_base_url = server_location::ResolveStreamingBaseUrl(
        stream_settings.region,
        session.provider.streaming_service_url,
        automatic_region_url);
    if (streaming_base_url.empty())
        throw std::runtime_error("The selected GeForce NOW server location is invalid.");
    std::string url = streaming_base_url +
        "v2/session?keyboardLayout=en-US_qwerty&languageCode=" +
        stream_settings.game_language;

    std::vector<std::string> headers = {
        "Authorization: GFNJWT " + jwt_token,
        "Content-Type: application/json",
        "nv-client-id: " + client_id_,
        "nv-browser-type: CHROME",
        "nv-client-streamer: WEBRTC",
        "nv-client-type: BROWSER",
        "nv-client-version: " + std::string(kBrowserClientVersion),
        "nv-device-make: UNKNOWN",
        "nv-device-model: UNKNOWN",
        "nv-device-os: WINDOWS",
        "nv-device-type: DESKTOP",
        "x-device-id: " + device_id,
        "Origin: https://play.geforcenow.com",
        "Referer: https://play.geforcenow.com/"
    };

    std::string network_test_session_id;
    std::string network_test_trace;
    try
    {
        network_test_session_id = CreateNetworkTestSession(
            http_client_,
            streaming_base_url,
            headers,
            proxy_url,
            stream_settings);
        network_test_trace = network_test_session_id.empty()
            ? "unavailable; launch will use regional endpoint without a test ID"
            : "created";
    }
    catch (const std::exception& ex)
    {
        network_test_trace =
            "failed; launch will use regional endpoint without a test ID: " +
            std::string(ex.what());
    }
    std::string body = BuildSessionBody(
        launch_app_id,
        internal_title,
        device_id,
        sub_session_id,
        network_test_session_id,
        stream_settings);
    ResetSessionTraceLog("StartSession appId=" + launch_app_id +
                         " store=" + (launch_store.empty() ? "unknown" : launch_store) +
                         " internalTitle=" + (internal_title.empty() ? "missing" : internal_title));
    if (!automatic_region_trace.empty())
        AppendSessionTraceLog("START region=" + automatic_region_trace);
    AppendSessionTraceLog("START nettest=" + network_test_trace);
    AppendSessionTraceLog("START url=" + url);
    AppendSessionTraceLog(
        "START settings=" + std::to_string(stream_settings.width) + "x" +
        std::to_string(stream_settings.height) + "@" + std::to_string(stream_settings.fps) +
        " bitrate=" + std::to_string(stream_settings.bitrate_kbps) +
        "kbps language=" + stream_settings.game_language +
        " persistGameSettings=" +
        std::to_string(stream_settings.persist_game_settings ? 1 : 0) +
        " deviceId=" + device_id);
    AppendSessionTraceLog("START headers:\n" + HeadersForTrace(headers));
    AppendSessionTraceLog("START request body:\n" + JsonForTrace(body));

    HttpResponse response = http_client_.Post(url, kBrowserUserAgent, headers, body, proxy_url);
    if (response.status_code == 401)
    {
        session = ForceRefreshSavedSession(session);
        jwt_token = ResolveSessionJwt(session);
        headers[0] = "Authorization: GFNJWT " + jwt_token;
        AppendSessionTraceLog("START authorization rejected; refreshed token and retrying once");
        response = http_client_.Post(url, kBrowserUserAgent, headers, body, proxy_url);
    }
    AppendSessionTraceLog("START response HTTP " + std::to_string(response.status_code));
    AppendSessionTraceLog("START response body:\n" + JsonForTrace(response.body));

    JsonPtr root(nullptr, &json_decref);
    try {
        root = LoadJson(response.body);
    } catch (const std::exception& e) {
        AppendSessionTraceLog(std::string("START JSON parse error: ") + e.what());
    }

    const bool app_patching = root && IsAppPatchingResponse(root.get());
    if (root)
    {
        json_t* req_status = json_object_get(root.get(), "requestStatus");
        if (req_status && GetInteger(req_status, "statusCode") != 1 && !app_patching)
        {
            const std::string error = BuildCloudMatchErrorMessage("StartSession", response.status_code, root.get());
            AppendSessionTraceLog("START api error: " + error);
            throw std::runtime_error(error);
        }
    }

    if (response.status_code != 200 && response.status_code != 202 && !app_patching)
    {
        const std::string error = BuildCloudMatchErrorMessage("StartSession", response.status_code, root.get());
        AppendSessionTraceLog("START http error: " + error);
        throw std::runtime_error(error);
    }

    if (!root) {
        AppendSessionTraceLog("START failed: empty or invalid JSON");
        throw std::runtime_error("StartSession failed: Empty or invalid JSON" + SessionTraceHint());
    }

    SessionInfo info;
    info.app_patching = app_patching;
    CollectIceServersFromObject(root.get(), info);

    json_t* sess = json_object_get(root.get(), "session");
    if (sess)
    {
        json_t* s_id = json_object_get(sess, "sessionId");
        if (s_id && json_is_string(s_id))
            info.session_id = json_string_value(s_id);
        info.app_id = ExtractSessionAppId(sess);
        if (info.app_id.empty()) info.app_id = launch_app_id;

        json_t* status = json_object_get(sess, "status");
        if (status)
            info.status = ParseSessionStatus(status);

        json_t* qp = json_object_get(sess, "queuePosition");
        if (qp && json_is_integer(qp))
            info.queue_position = json_integer_value(qp);

        ApplySeatSetupInfo(sess, info);

        ApplySessionNetworkInfo(sess, info);
        ApplyQueueAdInfo(sess, info);
        info.streaming_base_url = ResolveSessionControlBaseUrl(sess, streaming_base_url);
    }

    // CloudMatch sometimes places this field at the root. Preserve that
    // compatibility, but trace both sources so future queue jumps are auditable.
    const int start_session_queue = WireInteger(json_object_get(sess, "queuePosition"), -1);
    const int start_seat_queue = WireInteger(
        json_object_get(json_object_get(sess, "seatSetupInfo"), "queuePosition"), -1);
    const int start_root_queue = WireInteger(json_object_get(root.get(), "queuePosition"), -1);
    if (start_root_queue >= 0)
        info.queue_position = start_root_queue;
    if (info.streaming_base_url.empty())
        info.streaming_base_url = streaming_base_url;

    if (info.session_id.empty()) {
        AppendSessionTraceLog("START failed: session ID missing after successful response");
        throw std::runtime_error("Failed to parse session ID from response" + SessionTraceHint());
    }

    if (app_patching)
        AppendSessionTraceLog("START pending reason=app_patching; polling created session");
    RememberActiveCloudSession(
        session, info.session_id, launch_app_id, info.streaming_base_url);
    AppendSessionTraceLog(
        "START queue_sources session=" + std::to_string(start_session_queue) +
        " seatSetup=" + std::to_string(start_seat_queue) +
        " root=" + std::to_string(start_root_queue) +
        " selected=" + std::to_string(info.queue_position));
    AppendSessionTraceLog("START parsed: " + SessionInfoTraceSummary(info));
    try
    {
        AnswerQueueAds(session, info, headers, proxy_url);
    }
    catch (...)
    {
        try { StopSession(session, info.session_id); } catch (...) {}
        throw;
    }
    return info;
}

SessionInfo GfnClient::PollSession(AuthSession& session, const std::string& session_id) const
{
    session = EnsureFreshSavedSession(session);
    std::string jwt_token = ResolveSessionJwt(session);
    const std::string device_id = GenerateDeviceId();
    const std::string proxy_url = community_proxy::EnabledUrl(LoadStreamSettings());
    std::string streaming_base_url =
        LoadActiveCloudSessionStreamingBaseUrl(session, session_id);
    if (streaming_base_url.empty())
        streaming_base_url = ResolveConfiguredStreamingBaseUrl(session);
    std::string url = streaming_base_url + "v2/session/" + session_id;

    std::vector<std::string> headers = {
        "Authorization: GFNJWT " + jwt_token,
        "nv-client-id: " + client_id_,
        "nv-browser-type: CHROME",
        "nv-client-streamer: WEBRTC",
        "nv-client-type: BROWSER",
        "nv-client-version: " + std::string(kBrowserClientVersion),
        "nv-device-make: UNKNOWN",
        "nv-device-model: UNKNOWN",
        "nv-device-os: WINDOWS",
        "nv-device-type: DESKTOP",
        "x-device-id: " + device_id,
        "Content-Type: application/json"
    };

    // Queue polling is expected to repeat for minutes. Do not dump request
    // headers and the full JSON response on every successful poll: on PS4 this
    // caused hundreds of file opens/flushes and made the diagnostic itself a
    // source of stalls. Keep detailed bodies for error branches only.
    HttpResponse response = http_client_.Get(url, kBrowserUserAgent, headers, proxy_url);
    if (response.status_code == 401)
    {
        session = ForceRefreshSavedSession(session);
        jwt_token = ResolveSessionJwt(session);
        headers[0] = "Authorization: GFNJWT " + jwt_token;
        AppendSessionTraceLog("POLL authorization rejected; refreshed token and retrying once");
        response = http_client_.Get(url, kBrowserUserAgent, headers, proxy_url);
    }
    JsonPtr root(nullptr, &json_decref);
    try {
        root = LoadJson(response.body);
    } catch (const std::exception& e) {
        AppendSessionTraceLog(std::string("POLL JSON parse error: ") + e.what());
    }

    const bool app_patching = root && IsAppPatchingResponse(root.get());
    if (root)
    {
        json_t* req_status = json_object_get(root.get(), "requestStatus");
        if (req_status && GetInteger(req_status, "statusCode") != 1 && !app_patching)
        {
            const std::string error = BuildCloudMatchErrorMessage("PollSession", response.status_code, root.get());
            AppendSessionTraceLog("POLL api error: " + error);
            throw std::runtime_error(error);
        }
    }

    if (response.status_code != 200 && !app_patching)
    {
        const std::string error = BuildCloudMatchErrorMessage("PollSession", response.status_code, root.get());
        AppendSessionTraceLog("POLL http error: " + error);
        throw std::runtime_error(error);
    }

    if (!root) {
        AppendSessionTraceLog("POLL failed: empty or invalid JSON");
        throw std::runtime_error("PollSession failed: Empty or invalid JSON" + SessionTraceHint());
    }

#ifdef __SWITCH__
    // This diagnostic dump belongs to the original Switch app only.
    const std::string redacted_session = JsonForTrace(response.body);
    FILE* session_dump = fopen("sdmc:/switch/SwitchNOW/switchnow_session.json", "w");
    if (session_dump) {
        fputs(redacted_session.c_str(), session_dump);
        fclose(session_dump);
    }
#endif

    SessionInfo info;
    info.session_id = session_id;
    info.app_patching = app_patching;
    info.streaming_base_url = streaming_base_url;
    CollectIceServersFromObject(root.get(), info);

    json_t* sess = json_object_get(root.get(), "session");
    if (sess)
    {
        info.app_id = ExtractSessionAppId(sess);
        json_t* status = json_object_get(sess, "status");
        if (status)
            info.status = ParseSessionStatus(status);

        info.queue_position = WireInteger(json_object_get(sess, "queuePosition"), 0);
        ApplySeatSetupInfo(sess, info);
        ApplySessionNetworkInfo(sess, info);
        ApplyQueueAdInfo(sess, info);
        info.streaming_base_url = ResolveSessionControlBaseUrl(sess, streaming_base_url);
    }
    else
    {
        AppendSessionTraceLog("POLL response missing session object");
        throw std::runtime_error("PollSession returned no session object" + SessionTraceHint());
    }

    const int session_queue = WireInteger(json_object_get(sess, "queuePosition"), -1);
    const int seat_queue = WireInteger(
        json_object_get(json_object_get(sess, "seatSetupInfo"), "queuePosition"), -1);
    const int root_queue = WireInteger(json_object_get(root.get(), "queuePosition"), -1);
    if (root_queue >= 0)
        info.queue_position = root_queue;
    if (info.streaming_base_url.empty())
        info.streaming_base_url = streaming_base_url;

    UpdateActiveCloudSessionStreamingBaseUrl(session, session_id, info.streaming_base_url);

    const int poll_number = ++poll_count_;
    const bool notable = poll_number == 1 || poll_number % 10 == 0 ||
        info.status != last_logged_status_ || info.queue_position != last_logged_queue_position_ ||
        info.ads_pending != last_logged_ads_pending_ || !info.queue_ad_ids.empty() || info.status >= 2;
    if (notable)
    {
        AppendSessionTraceLog(
            "POLL_DIAG poll=" + std::to_string(poll_number) +
            " status=" + std::to_string(info.status) +
            " queue.session=" + std::to_string(session_queue) +
            " queue.seatSetup=" + std::to_string(seat_queue) +
            " queue.root=" + std::to_string(root_queue) +
            " queue.selected=" + std::to_string(info.queue_position) +
            " adsPending=" + std::to_string(info.ads_pending ? 1 : 0) +
            " adIds=" + std::to_string(info.queue_ad_ids.size()) +
            " controlBase=" + info.streaming_base_url +
            " signaling=" + (info.signaling_url.empty() ? "missing" : "valid") +
            " media=" + (info.media_ip.empty() ? "missing" : info.media_ip) +
            ":" + std::to_string(info.media_port));
        // v1.22.2: volcar el JSON completo solo en el primer sondeo, al aparecer anuncios
        // o al cambiar a estado listo (status >= 2), evitando saturar diagnostic.log en cola.
        if (poll_number == 1 || !info.queue_ad_ids.empty() ||
            (info.status >= 2 && info.status != last_logged_status_))
            AppendSessionTraceLog("POLL response body:\n" + JsonForTrace(response.body));
        last_logged_status_ = info.status;
        last_logged_queue_position_ = info.queue_position;
        last_logged_ads_pending_ = info.ads_pending;
    }

    if (app_patching)
        AppendSessionTraceLog("POLL pending reason=app_patching");

    AnswerQueueAds(session, info, headers, proxy_url);
    AppendSessionTraceLog("POLL parsed: " + SessionInfoTraceSummary(info));
    return info;
}

void GfnClient::AnswerQueueAds(
    AuthSession& session, SessionInfo& info,
    std::vector<std::string> headers, const std::string& proxy_url) const
{
    if (info.status > 3 && info.status != 6)
        return;

    const std::string key = session.user.user_id + ":" + info.session_id;
    if (ad_session_key_ != key)
    {
        ad_session_key_ = key;
        ad_attempts_.clear();
        ad_pending_polls_ = 0;
        poll_count_ = 0;
        last_logged_queue_position_ = -1;
        last_logged_status_ = -999;
        last_logged_ads_pending_ = false;
    }

    for (const std::string& id : info.queue_ad_ids)
    {
        if (ad_attempts_.size() >= 32 && ad_attempts_.find(id) == ad_attempts_.end())
            throw std::runtime_error("NVIDIA returned too many queue ads.");
        ad_attempts_.try_emplace(id, 0);
    }

    bool pending = info.ads_pending && ad_attempts_.empty();
    const std::string base_url = info.streaming_base_url.empty()
        ? ResolveConfiguredStreamingBaseUrl(session) : info.streaming_base_url;

    for (auto& entry : ad_attempts_)
    {
        const std::string& id = entry.first;
        int& attempts = entry.second;
        if (attempts < 0)
            continue;
        if (attempts >= 3)
            throw std::runtime_error("Unable to report unsupported NVIDIA queue ad playback. Please try again.");

        ++attempts;
        const std::string body = BuildQueueAdCancellationBody(id);
        const std::string url = base_url + "v2/session/" + info.session_id;
        HttpResponse response;
        try
        {
            AppendSessionTraceLog("QUEUEAD report begin adId=" + id + " attempt=" + std::to_string(attempts));
            response = http_client_.Request("PUT", url, kBrowserUserAgent, headers, body, proxy_url);
        }
        catch (const std::exception& ex)
        {
            AppendSessionTraceLog("QUEUEAD transport error=" + std::string(ex.what()));
            pending = true;
            break;
        }

        if (response.status_code == 401)
        {
            session = ForceRefreshSavedSession(session);
            headers[0] = "Authorization: GFNJWT " + ResolveSessionJwt(session);
            try
            {
                response = http_client_.Request("PUT", url, kBrowserUserAgent, headers, body, proxy_url);
            }
            catch (const std::exception& ex)
            {
                AppendSessionTraceLog("QUEUEAD retry transport error=" + std::string(ex.what()));
                pending = true;
                break;
            }
        }

        AppendSessionTraceLog("QUEUEAD response HTTP " + std::to_string(response.status_code) +
            " bytes=" + std::to_string(response.body.size()));
        if (CloudMatchResponseSucceeded(response))
        {
            attempts = -1;
            AppendSessionTraceLog("QUEUEAD reported unsupported playback adId=" + id);
            continue;
        }
        if (response.status_code >= 400 && response.status_code < 500 && response.status_code != 429)
            throw std::runtime_error("NVIDIA rejected queue-ad cancellation (HTTP " +
                std::to_string(response.status_code) + ").");

        pending = true;
        break;
    }

    const bool outstanding = std::any_of(ad_attempts_.begin(), ad_attempts_.end(),
        [](const auto& item) { return item.second >= 0; });
    info.ads_pending = pending || outstanding;
    if (std::any_of(ad_attempts_.begin(), ad_attempts_.end(),
        [](const auto& item) { return item.second >= 3; }))
        throw std::runtime_error("Unable to report unsupported NVIDIA queue ad playback. Please try again.");

    if (info.ads_pending)
    {
        // v1.14: NVIDIA a menudo mantiene sessionAdsRequired=true con sessionAds=[]
        // mientras la sesion avanza en cola (ej. queuePosition=1, seatSetupStep=5).
        // Abortar a los 12 polls mataba sesiones sanas a punto de conectar.
        if (info.status == 1 && ad_attempts_.empty())
        {
            ad_pending_polls_ = 0;
        }
        else if ((info.status == 2 || info.status == 3) && ad_attempts_.empty() &&
                 !info.signaling_url.empty() && !info.media_ip.empty() && info.media_port > 0)
        {
            if (++ad_pending_polls_ >= 4)
            {
                AppendSessionTraceLog("QUEUEAD clearing stale ads_pending flag on ready session");
                info.ads_pending = false;
                ad_pending_polls_ = 0;
            }
        }
        else if (++ad_pending_polls_ >= 60)
        {
            throw std::runtime_error("NVIDIA queue ads did not become available for cancellation in time.");
        }
    }
    else
    {
        ad_pending_polls_ = 0;
    }
}

std::vector<SessionInfo> GfnClient::FetchActiveSessions(AuthSession& session) const
{
    std::vector<SessionInfo> results;
    session = EnsureFreshSavedSession(session);
    std::string jwt_token = ResolveSessionJwt(session);
    const std::string device_id = GenerateDeviceId();
    const StreamSettings stream_settings = LoadStreamSettings();
    const std::string proxy_url = community_proxy::EnabledUrl(stream_settings);

    std::vector<std::string> candidate_bases;
    // v1.22.2: consultar primero el controlBase real donde NVIDIA alojo la sesion
    // (p. ej. np-atl-04 tras migracion desde us-virginia) para no perder reanudaciones.
    const std::string remembered_id = LoadActiveCloudSessionId(session);
    if (!remembered_id.empty())
    {
        const std::string remembered_base =
            server_location::NormalizeStreamingBaseUrl(
                LoadActiveCloudSessionStreamingBaseUrl(session, remembered_id));
        if (!remembered_base.empty())
            candidate_bases.push_back(remembered_base);
    }
    const std::string configured_base = ResolveConfiguredStreamingBaseUrl(session);
    if (!configured_base.empty() &&
        std::find(candidate_bases.begin(), candidate_bases.end(), configured_base) == candidate_bases.end())
        candidate_bases.push_back(configured_base);
    const std::string provider_base =
        server_location::NormalizeStreamingBaseUrl(session.provider.streaming_service_url);
    if (!provider_base.empty() &&
        std::find(candidate_bases.begin(), candidate_bases.end(), provider_base) == candidate_bases.end())
        candidate_bases.push_back(provider_base);

    std::vector<std::string> headers = {
        "Authorization: GFNJWT " + jwt_token,
        "nv-client-id: " + client_id_,
        "nv-browser-type: CHROME",
        "nv-client-streamer: WEBRTC",
        "nv-client-type: BROWSER",
        "nv-client-version: " + std::string(kBrowserClientVersion),
        "nv-device-make: UNKNOWN",
        "nv-device-model: UNKNOWN",
        "nv-device-os: WINDOWS",
        "nv-device-type: DESKTOP",
        "x-device-id: " + device_id,
        "Origin: https://play.geforcenow.com",
        "Referer: https://play.geforcenow.com/"
    };

    auto append_unique = [&](const SessionInfo& candidate) {
        if (candidate.session_id.empty()) return;
        if (candidate.status != 1 && candidate.status != 2 && candidate.status != 3) return;
        for (const auto& existing : results)
            if (existing.session_id == candidate.session_id)
                return;
        results.push_back(candidate);
    };

    for (const std::string& base_url : candidate_bases)
    {
        const std::string url = base_url + "v2/session";
        HttpResponse response;
        try
        {
            response = http_client_.Request("GET", url, kBrowserUserAgent, headers, {}, proxy_url);
            if (response.status_code == 401)
            {
                session = ForceRefreshSavedSession(session);
                jwt_token = ResolveSessionJwt(session);
                headers[0] = "Authorization: GFNJWT " + jwt_token;
                response = http_client_.Request("GET", url, kBrowserUserAgent, headers, {}, proxy_url);
            }
        }
        catch (...)
        {
            continue;
        }
        if (response.status_code < 200 || response.status_code >= 300 || response.body.empty())
            continue;

        JsonPtr root = LoadJson(response.body);
        if (!root || !json_is_object(root.get()))
            continue;

        const char* array_keys[] = {"sessions", "otherUserSessions"};
        for (const char* key : array_keys)
        {
            json_t* arr = json_object_get(root.get(), key);
            if (!arr || !json_is_array(arr)) continue;
            size_t idx = 0;
            json_t* item = nullptr;
            json_array_foreach(arr, idx, item)
            {
                SessionInfo parsed;
                if (ParseSessionObjectToInfo(item, base_url, parsed))
                {
                    CollectIceServersFromObject(root.get(), parsed);
                    append_unique(parsed);
                }
            }
        }
        json_t* single = json_object_get(root.get(), "session");
        if (single && json_is_object(single))
        {
            SessionInfo parsed;
            if (ParseSessionObjectToInfo(single, base_url, parsed))
            {
                CollectIceServersFromObject(root.get(), parsed);
                append_unique(parsed);
            }
        }
        if (!results.empty())
            break;
    }

    for (auto& info : results)
    {
        if (!info.streaming_base_url.empty())
            RememberActiveCloudSession(session, info.session_id, info.app_id, info.streaming_base_url);
        if ((info.status == 2 || info.status == 3) &&
            (info.signaling_url.empty() || info.media_ip.empty() || info.media_port <= 0))
        {
            try
            {
                SessionInfo refreshed = PollSession(session, info.session_id);
                if (!refreshed.session_id.empty())
                {
                    if (refreshed.app_id.empty()) refreshed.app_id = info.app_id;
                    info = std::move(refreshed);
                }
            }
            catch (...) {}
        }
    }

    return results;
}

void GfnClient::StopSession(AuthSession& session, const std::string& session_id) const
{
    session = EnsureFreshSavedSession(session);
    std::string jwt_token = ResolveSessionJwt(session);
    const std::string device_id = GenerateDeviceId();
    const std::string proxy_url = community_proxy::EnabledUrl(LoadStreamSettings());
    std::string streaming_base_url =
        LoadActiveCloudSessionStreamingBaseUrl(session, session_id);
    if (streaming_base_url.empty())
        streaming_base_url = ResolveConfiguredStreamingBaseUrl(session);
    std::string url = streaming_base_url + "v2/session/" + session_id;

    std::vector<std::string> headers = {
        "Authorization: GFNJWT " + jwt_token,
        "nv-client-id: " + client_id_,
        "nv-browser-type: CHROME",
        "nv-client-streamer: WEBRTC",
        "nv-client-type: BROWSER",
        "nv-client-version: " + std::string(kBrowserClientVersion),
        "nv-device-make: UNKNOWN",
        "nv-device-model: UNKNOWN",
        "nv-device-os: WINDOWS",
        "nv-device-type: DESKTOP",
        "x-device-id: " + device_id,
        "Content-Type: application/json"
    };

    AppendSessionTraceLog("STOP url=" + url);
    AppendSessionTraceLog("STOP headers:\n" + HeadersForTrace(headers));
    HttpResponse response = http_client_.Request(
        "DELETE", url, kBrowserUserAgent, headers, {}, proxy_url);
    if (response.status_code == 401)
    {
        session = ForceRefreshSavedSession(session);
        jwt_token = ResolveSessionJwt(session);
        headers[0] = "Authorization: GFNJWT " + jwt_token;
        AppendSessionTraceLog("STOP authorization rejected; refreshed token and retrying once");
        response = http_client_.Request(
            "DELETE", url, kBrowserUserAgent, headers, {}, proxy_url);
    }
    AppendSessionTraceLog("STOP response HTTP " + std::to_string(response.status_code));
    AppendSessionTraceLog("STOP response body:\n" + JsonForTrace(response.body));
    if (CloudMatchResponseSucceeded(response) || response.status_code == 404)
    {
        ForgetActiveCloudSession(session_id);
        if (ad_session_key_ == session.user.user_id + ":" + session_id)
        {
            ad_session_key_.clear();
            ad_attempts_.clear();
            ad_pending_polls_ = 0;
            poll_count_ = 0;
            last_logged_queue_position_ = -1;
            last_logged_status_ = -999;
            last_logged_ads_pending_ = false;
        }
        return;
    }

    throw std::runtime_error("StopSession failed with HTTP " + std::to_string(response.status_code));
}

void GfnClient::CleanupStaleCloudSession(AuthSession& session) const
{
    const std::string stale_session_id = LoadActiveCloudSessionId(session);
    if (stale_session_id.empty())
        return;

    AppendAuthLog("session: cleaning stale CloudMatch session before launch");
    try
    {
        StopSession(session, stale_session_id);
    }
    catch (const std::exception& e)
    {
        const std::string error = e.what();
        if (error.find("HTTP 403") == std::string::npos)
            throw;

        // Builds before the stable-device fix created CloudMatch sessions with
        // a shared placeholder identity. They cannot be deleted with the new,
        // installation-specific identity and must not block the next launch.
        AppendAuthLog("session: discarded legacy stale-session marker after HTTP 403");
        ForgetActiveCloudSession(stale_session_id);
    }
}


} // namespace opennow
