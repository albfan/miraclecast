/*
 * MiracleCast - Wifi-Display/Miracast Implementation
 *
 * Copyright (c) 2013-2014 David Herrmann <dh.herrmann@gmail.com>
 *
 * MiracleCast is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 *
 * MiracleCast is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with MiracleCast; If not, see <http://www.gnu.org/licenses/>.
 */

#include <limits.h>
#include "ctl-sink.h"

/*
 * RTSP Session
 */

static int sink_req_fn(struct rtsp *bus, struct rtsp_message *m, void *data)
{
	cli_debug("INCOMING: %s\n", rtsp_message_get_raw(m));
	return 0;
}

static void sink_handle_options(struct ctl_sink *s,
				struct rtsp_message *m)
{
	_rtsp_message_unref_ struct rtsp_message *rep = NULL;
	int r;

	r = rtsp_message_new_reply_for(m, &rep, RTSP_CODE_OK, NULL);
	if (r < 0)
		return cli_vERR(r);

	/* Use raw value: "<s>" quotes strings containing spaces/commas, which
	 * turns the list of supported methods into a single bogus one. */
	r = rtsp_message_append(rep, "<&>",
				"Public",
				"org.wfa.wfd1.0, GET_PARAMETER, SET_PARAMETER");
	if (r < 0)
		return cli_vERR(r);

	rtsp_message_seal(rep);
	cli_debug("OUTGOING: %s\n", rtsp_message_get_raw(rep));

	r = rtsp_send(s->rtsp, rep);
	if (r < 0)
		return cli_vERR(r);

	rtsp_message_unref(rep);
	rep = NULL;

	r = rtsp_message_new_request(s->rtsp,
				     &rep,
				     "OPTIONS",
				     "*");
	if (r < 0)
		return cli_vERR(r);

	r = rtsp_message_append(rep, "<s>",
				"Require",
				"org.wfa.wfd1.0");
	if (r < 0)
		return cli_vERR(r);

	rtsp_message_seal(rep);
	cli_debug("OUTGOING: %s\n", rtsp_message_get_raw(rep));

	r = rtsp_call_async(s->rtsp, rep, sink_req_fn, NULL, 0, NULL);
	if (r < 0)
		return cli_vERR(r);
}

static void sink_handle_get_parameter(struct ctl_sink *s,
                                      struct rtsp_message *m)
{
    _rtsp_message_unref_ struct rtsp_message *rep = NULL;
    int r;

    r = rtsp_message_new_reply_for(m, &rep, RTSP_CODE_OK, NULL);
    if (r < 0)
        return cli_vERR(r);

    /* wfd_content_protection */
    check_and_response_option("wfd_content_protection", "none");
    GHashTable* protocol_extensions = s->protocol_extensions;
    /* wfd_video_formats */
    gchar* wfd_video_formats = NULL;
    if (protocol_extensions != NULL) {
        gchar* wfd_video_formats_extension = g_hash_table_lookup(protocol_extensions, WFD_VIDEO_FORMATS);
        if (wfd_video_formats_extension != NULL) {
            wfd_video_formats = wfd_video_formats_extension;
        }
    }
    bool create_wfd_video_formats = wfd_video_formats == NULL;
    if (create_wfd_video_formats) {
        gchar video_formats[128];
        sprintf(video_formats, "00 00 01 10 %08x %08x %08x 00 0000 0000 00 none none",
                s->resolutions_cea, s->resolutions_vesa, s->resolutions_hh);
        wfd_video_formats = strdup(video_formats);
    }
    check_and_response_option(WFD_VIDEO_FORMATS, wfd_video_formats);
    if (create_wfd_video_formats) {
        g_free(wfd_video_formats);
    }

    /* wfd_audio_codecs */
    gchar* wfd_audio_codecs = "AAC 00000007 00";
    if (protocol_extensions != NULL) {
        gchar* wfd_audio_codecs_extension = g_hash_table_lookup(protocol_extensions, WFD_AUDIO_CODECS);
        if (wfd_audio_codecs_extension != NULL) {
            wfd_audio_codecs = wfd_audio_codecs_extension;
        }
    }
    check_and_response_option(WFD_AUDIO_CODECS, wfd_audio_codecs);

    /* wfd_client_rtp_ports */
    char wfd_client_rtp_ports[128];
    sprintf(wfd_client_rtp_ports, "RTP/AVP/UDP;unicast %d 0 mode=play", rstp_port);
    check_and_response_option("wfd_client_rtp_ports", wfd_client_rtp_ports);

    if (protocol_extensions != NULL) {
        GList* extension_keys = g_hash_table_get_keys(protocol_extensions);
        for (int i = 0; i<g_list_length(extension_keys); i++) {
            gchar* key = g_list_nth_data(extension_keys, i);
            if (g_strcmp0(key, WFD_VIDEO_FORMATS) == 0
                || g_strcmp0(key, WFD_AUDIO_CODECS) == 0
                || g_strcmp0(key, WFD_UIBC_CAPABILITY) == 0) {
                continue;
            }
            gchar* value = g_hash_table_lookup(protocol_extensions, key);
            check_and_response_option(key, value);
        }
    }

    /*
     * Windows sends nothing more (no M4) until every parameter it asked for
     * is answered, so answer the other ones too: "none" for what is not
     * supported. Values set in the ini file (extends.*) take precedence.
     */
    char hostname[HOST_NAME_MAX + 1] = "MiracleCast";
    gethostname(hostname, sizeof(hostname));
    hostname[HOST_NAME_MAX] = '\0';
    const char *defaults[][2] = {
        { "wfd_display_edid", "none" },
        { "wfd_connector_type", "05" },
        { "wfd_idr_request_capability", "1" },
        { "wfd2_rotation_capability", "none" },
        { "wfd2_video_formats", "none" },
        { "wfd2_audio_codecs", "none" },
        { "wfd2_video_stream_control", "none" },
        { "intel_friendly_name", hostname },
        { "intel_sink_manufacturer_name", "MiracleCast" },
        { "intel_sink_model_name", "miracle-sink" },
        { "intel_sink_version", "1.0" },
        { "intel_sink_device_URL", "none" },
        { "microsoft_latency_management_capability", "none" },
        { "microsoft_format_change_capability", "none" },
        { "microsoft_diagnostics_capability", "none" },
        { "microsoft_cursor", "none" },
        { "microsoft_rtcp_capability", "none" },
        { "microsoft_video_formats", "none" },
        { "microsoft_max_bitrate", "none" },
        { "microsoft_multiscreen_projection", "none" },
        { "microsoft_audio_mute", "none" },
        { "microsoft_custom_video_formats", "none" },
        { "microsoft_color_space_conversion", "none" },
    };
    for (size_t i = 0; i < sizeof(defaults) / sizeof(defaults[0]); i++) {
        if (protocol_extensions != NULL
            && g_hash_table_contains(protocol_extensions, defaults[i][0]))
            continue;
        check_and_response_option(defaults[i][0], defaults[i][1]);
    }

    /* wfd_uibc_capability */
    if (uibc_option) {
        gchar* wfd_uibc_capability = "input_category_list=GENERIC;"
                                     "generic_cap_list=Mouse,SingleTouch;"
                                     "hidc_cap_list=none;"
                                     "port=none";
        if (protocol_extensions != NULL) {
            gchar* wfd_uibc_capability_extension = g_hash_table_lookup(protocol_extensions, WFD_UIBC_CAPABILITY);
            if (wfd_uibc_capability_extension != NULL) {
                wfd_uibc_capability = wfd_uibc_capability_extension;
            }
        }
        check_and_response_option(WFD_UIBC_CAPABILITY, wfd_uibc_capability);
    }

    rtsp_message_seal(rep);
    cli_debug("OUTGOING: %s\n", rtsp_message_get_raw(rep));

    r = rtsp_send(s->rtsp, rep);
    if (r < 0)
        return cli_vERR(r);
}

bool check_rtsp_option(struct rtsp_message *m, const char *option) {
	return rtsp_message_read(m, "{<>}", option) >= 0;
}

/*
 * The player needs a keyframe (IDR) before it can show anything. The source
 * sends one when the stream starts, but if the player is not listening yet, or
 * if packets get lost, it is missed and no other one follows. Thus, request
 * new ones (M13) a few times after PLAY: 1s, 2s, 4s, 8s and 16s into the stream.
 */
#define SINK_IDR_REQUESTS 5

static int sink_idr_fn(sd_event_source *source, uint64_t usec, void *data);

static void sink_stop_idr(struct ctl_sink *s)
{
	if (!s->idr_source)
		return;

	sd_event_source_set_enabled(s->idr_source, SD_EVENT_OFF);
	sd_event_source_unref(s->idr_source);
	s->idr_source = NULL;
}

static void sink_schedule_idr(struct ctl_sink *s)
{
	uint64_t usec;
	int r;

	sink_stop_idr(s);

	if (s->idr_count >= SINK_IDR_REQUESTS)
		return;

	/* wait as long as the stream has been running, but at least 1s */
	usec = s->idr_count ? 1ULL << (s->idr_count - 1) : 1;
	usec *= 1000ULL * 1000ULL;
	r = sd_event_add_time(s->event,
			      &s->idr_source,
			      CLOCK_MONOTONIC,
			      shl_now(CLOCK_MONOTONIC) + usec,
			      0,
			      sink_idr_fn,
			      s);
	if (r < 0)
		cli_vERR(r);
}

static int sink_idr_fn(sd_event_source *source, uint64_t usec, void *data)
{
	_rtsp_message_unref_ struct rtsp_message *req = NULL;
	struct ctl_sink *s = data;
	int r;

	++s->idr_count;
	sink_schedule_idr(s);

	r = rtsp_message_new_request(s->rtsp,
				     &req,
				     "SET_PARAMETER",
				     "rtsp://localhost/wfd1.0");
	if (r < 0)
		return cli_ERR(r);

	r = rtsp_message_append(req, "{&}", "wfd_idr_request");
	if (r < 0)
		return cli_ERR(r);

	rtsp_message_seal(req);
	cli_debug("OUTGOING: %s\n", rtsp_message_get_raw(req));

	r = rtsp_call_async(s->rtsp, req, sink_req_fn, NULL, 0, NULL);
	if (r < 0)
		cli_vERR(r);

	return 0;
}

static int sink_play_fn(struct rtsp *bus, struct rtsp_message *m, void *data)
{
	struct ctl_sink *s = data;

	cli_debug("INCOMING: %s\n", rtsp_message_get_raw(m));

	if (rtsp_message_is_reply(m, RTSP_CODE_OK, NULL)) {
		s->idr_count = 0;
		sink_schedule_idr(s);
	}

	return 0;
}

static int sink_setup_fn(struct rtsp *bus, struct rtsp_message *m, void *data)
{
	_rtsp_message_unref_ struct rtsp_message *rep = NULL;
	struct ctl_sink *s = data;
	const char *session;
	char *ns, *next;
	int r;

	cli_debug("INCOMING: %s\n", rtsp_message_get_raw(m));

	r = rtsp_message_read(m, "<s>", "Session", &session);
	if (r < 0)
		return cli_ERR(r);

	ns = strdup(session);
	if (!ns)
		return cli_ENOMEM();

	next = strchr(ns, ';');
	if (next)
		*next = '\0';

	free(s->session);
	s->session = ns;

	r = rtsp_message_new_request(s->rtsp,
				     &rep,
				     "PLAY",
				     s->url);
	if (r < 0)
		return cli_ERR(r);

	r = rtsp_message_append(rep, "<s>", "Session", s->session);
	if (r < 0)
		return cli_ERR(r);

	rtsp_message_seal(rep);
	cli_debug("OUTGOING: %s\n", rtsp_message_get_raw(rep));

	r = rtsp_call_async(s->rtsp, rep, sink_play_fn, s, 0, NULL);
	if (r < 0)
		return cli_ERR(r);

	return 0;
}

static int sink_set_format(struct ctl_sink *s,
					  unsigned int cea_res,
					  unsigned int vesa_res,
					  unsigned int hh_res)
{
	int hres, vres;

	if ((vfd_get_cea_resolution(cea_res, &hres, &vres) == 0) ||
		(vfd_get_vesa_resolution(vesa_res, &hres, &vres) == 0) ||
		(vfd_get_hh_resolution(hh_res, &hres, &vres) == 0)) {
		if (hres && vres) {
			s->hres = hres;
			s->vres = vres;
			ctl_fn_sink_resolution_set(s);
			return 0;
		}
	}

	return -EINVAL;
}

static void sink_handle_set_parameter(struct ctl_sink *s,
				      struct rtsp_message *m)
{
	_rtsp_message_unref_ struct rtsp_message *rep = NULL;
	const char *trigger;
	const char *url;
	char *uibc_config;
	const char *uibc_setting;
	char *nu;
	unsigned int cea_res, vesa_res, hh_res;
	int r;

	r = rtsp_message_new_reply_for(m, &rep, RTSP_CODE_OK, NULL);
	if (r < 0)
		return cli_vERR(r);

	rtsp_message_seal(rep);
	cli_debug("OUTGOING: %s\n", rtsp_message_get_raw(rep));

	r = rtsp_send(s->rtsp, rep);
	if (r < 0)
		return cli_vERR(r);

	rtsp_message_unref(rep);
	rep = NULL;

	/* M4 (or any other) can pass presentation URLs */
	r = rtsp_message_read(m, "{<s>}", "wfd_presentation_URL", &url);
	if (r >= 0) {
		if (!s->url || strcmp(s->url, url)) {
			nu = strdup(url);
			if (!nu)
				return cli_vENOMEM();

			free(s->url);
			s->url = nu;
			cli_debug("Got URL: %s\n", s->url);
		}
	}

	/* M4 (or any other) can pass presentation URLs */
	r = rtsp_message_read(m, "{<&>}", "wfd_uibc_capability", &uibc_config);
	if (r >= 0) {
		if (!s->uibc_config || strcmp(s->uibc_config, uibc_config)) {
            nu = strdup(uibc_config);
            if (!nu)
                return cli_vENOMEM();

            free(s->uibc_config);
            s->uibc_config = nu;

            if (!strcasecmp(uibc_config, "none")) {
                uibc_enabled = false;
            } else {
                char* token = strtok(uibc_config, ";");

                while (token) {
                    if (sscanf(token, "port=%d", &uibc_port)) {
                        log_debug("UIBC port: %d\n", uibc_port);
                        if (uibc_option) {
                            uibc_enabled = true;
                        }
                        break;
                    }
                    token = strtok(0, ";");
                }
            }
		}
	}

	/* M4 (or any other) can pass presentation URLs */
	r = rtsp_message_read(m, "{<s>}", "wfd_uibc_setting", &uibc_setting);
	if (r >= 0) {
		if (!s->uibc_setting || strcmp(s->uibc_setting, uibc_setting)) {
			nu = strdup(uibc_setting);
			if (!nu)
				return cli_vENOMEM();

			free(s->uibc_setting);
			s->uibc_setting = nu;
			cli_debug("uibc setting: %s\n", s->uibc_setting);
		}
	}
	/* M4 again */
	r = rtsp_message_read(m, "{<****hhh>}", "wfd_video_formats",
							&cea_res, &vesa_res, &hh_res);
	if (r == 0) {
		r = sink_set_format(s, cea_res, vesa_res, hh_res);
		if (r)
			return cli_vERR(r);
	}

	/* M5 */
	r = rtsp_message_read(m, "{<s>}", "wfd_trigger_method", &trigger);
	if (r < 0)
		return;

	if (!strcmp(trigger, "SETUP")) {
		if (!s->url) {
			cli_error("No valid wfd_presentation_URL\n");
			return;
		}

		r = rtsp_message_new_request(s->rtsp,
					     &rep,
					     "SETUP",
					     s->url);
		if (r < 0)
			return cli_vERR(r);

		char rtsp_setup[128];
		sprintf(rtsp_setup, "RTP/AVP/UDP;unicast;client_port=%d", rstp_port);
		r = rtsp_message_append(rep, "<s>", "Transport", rtsp_setup);
		if (r < 0)
			return cli_vERR(r);

		rtsp_message_seal(rep);
		cli_debug("OUTGOING: %s\n", rtsp_message_get_raw(rep));

		r = rtsp_call_async(s->rtsp, rep, sink_setup_fn, s, 0, NULL);
		if (r < 0)
			return cli_vERR(r);
	}
}

static void sink_handle(struct ctl_sink *s,
			struct rtsp_message *m)
{
	const char *method;

	cli_debug("INCOMING: %s\n", rtsp_message_get_raw(m));

	method = rtsp_message_get_method(m);
	if (!method)
		return;

	if (!strcmp(method, "OPTIONS")) {
		sink_handle_options(s, m);
	} else if (!strcmp(method, "GET_PARAMETER")) {
		sink_handle_get_parameter(s, m);
	} else if (!strcmp(method, "SET_PARAMETER")) {
		sink_handle_set_parameter(s, m);
	}
}

static int sink_rtsp_fn(struct rtsp *bus,
			struct rtsp_message *m,
			void *data)
{
	struct ctl_sink *s = data;

	if (!m)
		s->hup = true;
	else
		sink_handle(s, m);

	if (s->hup) {
		ctl_sink_close(s);
		ctl_fn_sink_disconnected(s);
	}

	return 0;
}

/*
 * Sink I/O
 */

static void sink_connected(struct ctl_sink *s)
{
	int r, val;
	socklen_t len;

	if (s->connected || s->hup)
		return;

	sd_event_source_set_enabled(s->fd_source, SD_EVENT_OFF);

	len = sizeof(val);
	r = getsockopt(s->fd, SOL_SOCKET, SO_ERROR, &val, &len);
	if (r < 0) {
		s->hup = true;
		cli_vERRNO();
		return;
	} else if (val) {
		s->hup = true;
		errno = val;
		cli_error("cannot connect to remote host (%d): %m",
			  errno);
		return;
	}

	cli_debug("connection established");

	r = rtsp_open(&s->rtsp, s->fd);
	if (r < 0)
		goto error;

	r = rtsp_attach_event(s->rtsp, s->event, 0);
	if (r < 0)
		goto error;

	r = rtsp_add_match(s->rtsp, sink_rtsp_fn, s);
	if (r < 0)
		goto error;

	s->connected = true;
	ctl_fn_sink_connected(s);
	return;

error:
	s->hup = true;
	cli_vERR(r);
}

static void sink_io(struct ctl_sink *s, uint32_t mask)
{
	if (mask & EPOLLOUT)
		sink_connected(s);

	if (mask & (EPOLLHUP | EPOLLERR)) {
		cli_notice("HUP/ERR on socket");
		s->hup = true;
	}

	if (s->hup) {
		ctl_sink_close(s);
		ctl_fn_sink_disconnected(s);
	}
}

static int sink_io_fn(sd_event_source *source,
		      int fd,
		      uint32_t mask,
		      void *data)
{
	sink_io(data, mask);
	return 0;
}

static int sink_connect(struct ctl_sink *s)
{
	int fd, r;

	if (!s)
		return cli_EINVAL();
	if (s->fd >= 0)
		return 0;
	if (!s->addr.ss_family || !s->addr_size)
		return cli_EINVAL();

	fd = socket(s->addr.ss_family,
		    SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK,
		    0);
	if (fd < 0)
		return cli_ERRNO();

	r = connect(fd, (struct sockaddr*)&s->addr, s->addr_size);
	if (r < 0) {
		r = -errno;
		if (r != -EINPROGRESS) {
			cli_vERR(r);
			goto err_close;
		}
	}

	r = sd_event_add_io(s->event,
			    &s->fd_source,
			    fd,
			    EPOLLHUP | EPOLLERR | EPOLLIN | EPOLLOUT | EPOLLET,
			    sink_io_fn,
			    s);
	if (r < 0) {
		cli_vERR(r);
		goto err_close;
	}

	s->fd = fd;
	return 0;

err_close:
	close(fd);
	return r;
}

static void sink_close(struct ctl_sink *s)
{
	if (!s || s->fd < 0)
		return;

	sink_stop_idr(s);
	rtsp_remove_match(s->rtsp, sink_rtsp_fn, s);
	rtsp_detach_event(s->rtsp);
	rtsp_unref(s->rtsp);
	s->rtsp = NULL;
	sd_event_source_unref(s->fd_source);
	s->fd_source = NULL;
	close(s->fd);
	s->fd = -1;
	s->connected = false;
	s->hup = false;
}

/*
 * Sink Management
 */

int ctl_sink_new(struct ctl_sink **out,
		 sd_event *event)
{
	struct ctl_sink *s;

	if (!out || !event)
		return cli_EINVAL();

	s = calloc(1, sizeof(*s));
	if (!s)
		return cli_ENOMEM();

	s->event = sd_event_ref(event);
	s->fd = -1;
	s->resolutions_cea = wfd_supported_res_cea;
	s->resolutions_vesa = wfd_supported_res_vesa;
	s->resolutions_hh = wfd_supported_res_hh;

	*out = s;
	return 0;
}

void ctl_sink_free(struct ctl_sink *s)
{
	if (!s)
		return;

	ctl_sink_close(s);
	free(s->target);
	free(s->session);
	free(s->url);
	sd_event_unref(s->event);
        if (s->protocol_extensions)
        	g_hash_table_destroy(s->protocol_extensions);
	free(s);
}

int ctl_sink_connect(struct ctl_sink *s, const char *target)
{
	struct sockaddr_in addr = { };
	char *t;
	int r;

	if (!s || !target || s->fd >= 0)
		return cli_EINVAL();

	addr.sin_family = AF_INET;
	addr.sin_port = htons(7236);
	r = inet_pton(AF_INET, target, &addr.sin_addr);
	if (r != 1)
		return cli_EINVAL();

	t = strdup(target);
	if (!t)
		return cli_ENOMEM();

	free(s->target);
	s->target = t;

	memcpy(&s->addr, &addr, sizeof(addr));
	s->addr_size = sizeof(addr);

	return sink_connect(s);
}

void ctl_sink_close(struct ctl_sink *s)
{
	if (!s)
		return;

	sink_close(s);
}

bool ctl_sink_is_connecting(struct ctl_sink *s)
{
	return s && s->fd >= 0 && !s->connected;
}

bool ctl_sink_is_connected(struct ctl_sink *s)
{
	return s && s->connected;
}

bool ctl_sink_is_closed(struct ctl_sink *s)
{
	return !s || s->fd < 0;
}
