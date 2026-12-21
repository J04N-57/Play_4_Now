#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#endif

#include "rtcp.h"

static uint32_t rtcp_read_u32(const uint8_t* data) {
  return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) | data[3];
}

static void rtcp_write_u32(uint8_t* data, uint32_t value) {
  data[0] = (uint8_t)(value >> 24);
  data[1] = (uint8_t)(value >> 16);
  data[2] = (uint8_t)(value >> 8);
  data[3] = (uint8_t)value;
}

int rtcp_parse_packet(const uint8_t* packet, size_t size, RtcpPacketView* view) {
  if (!packet || !view || size < 4 || (packet[0] >> 6) != 2)
    return -1;
  const size_t packet_size = (((size_t)packet[2] << 8) | packet[3]) * 4 + 4;
  if (packet_size > size)
    return -1;
  size_t content_size = packet_size;
  if (packet[0] & 0x20) {
    const uint8_t padding = packet[packet_size - 1];
    if (packet_size != size || padding == 0 || padding > packet_size - 4)
      return -1;
    content_size -= padding;
  }
  const uint8_t count = packet[0] & 0x1f;
  size_t minimum = 4;
  switch (packet[1]) {
    case RTCP_SR: minimum = 28 + 24 * count; break;
    case RTCP_RR: minimum = 8 + 24 * count; break;
    case RTCP_RTPFB:
    case RTCP_PSFB:
      minimum = 12;
      if (packet[1] == RTCP_PSFB && count == 1 && content_size != 12)
        return -1;
      if (packet[1] == RTCP_PSFB && count == 4 &&
          (content_size < 20 || (content_size - 12) % 8 != 0))
        return -1;
      break;
    case RTCP_APP: minimum = 12; break;
    case RTCP_XR: minimum = 8; break;
    case RTCP_BYE: minimum = 4 + 4 * count; break;
    case RTCP_SDES: {
      size_t offset = 4;
      for (uint8_t chunk = 0; chunk < count; ++chunk) {
        if (offset + 4 > content_size)
          return -1;
        offset += 4;
        for (;;) {
          if (offset >= content_size)
            return -1;
          const uint8_t item = packet[offset++];
          if (item == 0) {
            offset = (offset + 3) & ~(size_t)3;
            if (offset > content_size)
              return -1;
            break;
          }
          if (offset >= content_size)
            return -1;
          const size_t item_size = packet[offset++];
          if (item_size > content_size - offset)
            return -1;
          offset += item_size;
        }
      }
      if (offset != content_size)
        return -1;
      break;
    }
    default:
      if (packet[1] < 192 || packet[1] > 223)
        return -1;
      break;
  }
  if (content_size < minimum)
    return -1;
  *view = (RtcpPacketView){packet, packet_size, content_size, packet[1], count};
  return 0;
}

int rtcp_validate_compound(const uint8_t* packet, size_t size) {
  if (!packet || size == 0)
    return 0;
  size_t offset = 0;
  while (offset < size) {
    RtcpPacketView view;
    if (rtcp_parse_packet(packet + offset, size - offset, &view) != 0)
      return 0;
    offset += view.size;
  }
  return 1;
}

int rtcp_receiver_record_rtp(RtcpReceiverStats* stats, const uint8_t* packet,
                             size_t size, uint32_t now_ms) {
  if (!stats || !packet || size < 12 || (packet[0] >> 6) != 2)
    return 0;
  size_t offset = 12 + 4 * (size_t)(packet[0] & 0xf);
  if (offset > size)
    return 0;
  if (packet[0] & 0x10) {
    if (size - offset < 4)
      return 0;
    const size_t extension_size = (((size_t)packet[offset + 2] << 8) |
                                   packet[offset + 3]) * 4;
    offset += 4;
    if (extension_size > size - offset)
      return 0;
    offset += extension_size;
  }
  if ((packet[0] & 0x20) &&
      (packet[size - 1] == 0 || packet[size - 1] > size - offset))
    return 0;

  const uint32_t ssrc = rtcp_read_u32(packet + 8);
  const uint16_t sequence = ((uint16_t)packet[2] << 8) | packet[3];
  const uint32_t timestamp = rtcp_read_u32(packet + 4);
  if (stats->ssrc != ssrc)
    memset(stats, 0, sizeof(*stats));
  int in_order = 0;
  if (stats->initialized) {
    const uint16_t delta = sequence - stats->max_sequence;
    if (delta > 0 && delta < 3000) {
      if (sequence < stats->max_sequence)
        stats->cycles += 65536;
      stats->max_sequence = sequence;
      in_order = 1;
    } else if (delta > 0 && delta <= 65536 - 100) {
      if (sequence != stats->bad_sequence) {
        stats->bad_sequence = (sequence + 1u) & 0xffff;
        return 0;
      }
      memset(stats, 0, sizeof(*stats));
    }
  }
  if (!stats->initialized) {
    stats->ssrc = ssrc;
    stats->base_sequence = sequence;
    stats->max_sequence = sequence;
    stats->bad_sequence = 65536;
    stats->last_report_ms = now_ms;
    stats->initialized = 1;
    stats->last_arrival_ms = now_ms;
    stats->last_rtp_timestamp = timestamp;
  } else if (in_order) {
    // v1.25.2: solo actualizar el jitter RFC 3550 con paquetes en orden para que el
    // reordenamiento UDP del ISP no infle el jitter del RTCP RR y dispare DRC en NVIDIA.
    const int32_t difference = (int32_t)((now_ms - stats->last_arrival_ms) * 90u -
                                        (timestamp - stats->last_rtp_timestamp));
    const uint64_t absolute = difference < 0 ? (uint64_t)(-(int64_t)difference) : (uint64_t)difference;
    if (absolute < 90000u) {
      const uint64_t decay = (stats->jitter_q4 + 8) >> 4;
      stats->jitter_q4 += absolute;
      stats->jitter_q4 -= decay;
    }
    stats->last_arrival_ms = now_ms;
    stats->last_rtp_timestamp = timestamp;
  }
  stats->received++;
  return 1;
}

void rtcp_receiver_record_sr(RtcpReceiverStats* stats, const RtcpPacketView* view,
                              uint32_t now_ms) {
  if (!stats || !view || view->type != RTCP_SR || view->content_size < 28)
    return;
  const uint32_t ssrc = rtcp_read_u32(view->data + 4);
  if (stats->ssrc != 0 && stats->ssrc != ssrc)
    return;
  stats->ssrc = ssrc;
  stats->last_sr = (rtcp_read_u32(view->data + 8) << 16) |
                   (rtcp_read_u32(view->data + 12) >> 16);
  stats->last_sr_received_ms = now_ms;
  stats->have_sr = 1;
}

int rtcp_receiver_report_due(const RtcpReceiverStats* stats, uint32_t now_ms) {
  return stats && stats->initialized &&
         (uint32_t)(now_ms - stats->last_report_ms) >= RTCP_RECEIVER_REPORT_INTERVAL_MS;
}

void rtcp_receiver_report_sent(RtcpReceiverStats* stats, uint32_t now_ms, int success) {
  stats->last_report_ms = now_ms;
  if (success) {
    stats->expected_prior = stats->cycles + stats->max_sequence - stats->base_sequence + 1;
    stats->received_prior = stats->received;
  }
}

int rtcp_get_receiver_report(uint8_t* packet, size_t capacity, uint32_t sender_ssrc,
                             const RtcpReceiverStats* stats, uint32_t now_ms,
                             const char* cname) {
  if (!packet || !stats || !stats->initialized || !cname)
    return -1;
  const size_t cname_size = strlen(cname);
  if (cname_size == 0 || cname_size > 255)
    return -1;
  const size_t sdes_size = (11 + cname_size + 3) & ~(size_t)3;
  const size_t size = 32 + sdes_size;
  if (capacity < size)
    return -1;
  const uint64_t expected = stats->cycles + stats->max_sequence - stats->base_sequence + 1;
  const int64_t lost = (int64_t)expected - (int64_t)stats->received;
  const int32_t cumulative = lost > 0x7fffff ? 0x7fffff :
                            lost < -0x800000 ? -0x800000 : (int32_t)lost;
  const uint64_t expected_interval = expected - stats->expected_prior;
  const int64_t lost_interval = (int64_t)expected_interval -
                               (int64_t)(stats->received - stats->received_prior);
  const uint8_t fraction = expected_interval == 0 || lost_interval <= 0 ? 0 :
      (uint8_t)(((uint64_t)lost_interval * 256) / expected_interval);
  const uint64_t delay = stats->have_sr ?
      (uint64_t)(uint32_t)(now_ms - stats->last_sr_received_ms) * 65536 / 1000 : 0;

  memset(packet, 0, size);
  packet[0] = 0x81;
  packet[1] = RTCP_RR;
  packet[3] = 7;
  rtcp_write_u32(packet + 4, sender_ssrc);
  rtcp_write_u32(packet + 8, stats->ssrc);
  rtcp_write_u32(packet + 12, ((uint32_t)fraction << 24) | ((uint32_t)cumulative & 0xffffff));
  rtcp_write_u32(packet + 16, (uint32_t)(stats->cycles + stats->max_sequence));
  rtcp_write_u32(packet + 20, (uint32_t)(stats->jitter_q4 >> 4));
  rtcp_write_u32(packet + 24, stats->have_sr ? stats->last_sr : 0);
  rtcp_write_u32(packet + 28, delay > UINT32_MAX ? UINT32_MAX : (uint32_t)delay);
  packet[32] = 0x81;
  packet[33] = RTCP_SDES;
  packet[35] = (uint8_t)(sdes_size / 4 - 1);
  rtcp_write_u32(packet + 36, sender_ssrc);
  packet[40] = 1;
  packet[41] = (uint8_t)cname_size;
  memcpy(packet + 42, cname, cname_size);
  return (int)size;
}

int rtcp_probe(uint8_t* packet, size_t size) {
  if (size < 8)
    return 0;

  if ((packet[0] >> 6) != 2)
    return 0;

  const uint8_t packet_type = packet[1];
  return packet_type >= RTCP_FIR && packet_type <= RTCP_XR;
}

int rtcp_get_pli(uint8_t* packet, int len, uint32_t sender_ssrc, uint32_t media_ssrc) {
  if (packet == NULL || len != 12)
    return -1;

  memset(packet, 0, len);
  RtcpHeader* rtcp_header = (RtcpHeader*)packet;
  rtcp_header->version = 2;
  rtcp_header->type = RTCP_PSFB;
  rtcp_header->rc = 1;
  rtcp_header->length = htons((len / 4) - 1);
  const uint32_t network_sender_ssrc = htonl(sender_ssrc);
  const uint32_t network_media_ssrc = htonl(media_ssrc);
  memcpy(packet + 4, &network_sender_ssrc, 4);
  memcpy(packet + 8, &network_media_ssrc, 4);

  return 12;
}

int rtcp_get_nack(uint8_t* packet, int len, uint32_t sender_ssrc,
                  uint32_t media_ssrc, uint16_t packet_id, uint16_t bitmask) {
  if (packet == NULL || len != 16)
    return -1;

  memset(packet, 0, len);
  RtcpHeader* header = (RtcpHeader*)packet;
  header->version = 2;
  header->type = RTCP_RTPFB;
  header->rc = 1;
  header->length = htons((len / 4) - 1);

  const uint32_t network_sender_ssrc = htonl(sender_ssrc);
  const uint32_t network_media_ssrc = htonl(media_ssrc);
  const uint16_t network_packet_id = htons(packet_id);
  const uint16_t network_bitmask = htons(bitmask);
  memcpy(packet + 4, &network_sender_ssrc, sizeof(network_sender_ssrc));
  memcpy(packet + 8, &network_media_ssrc, sizeof(network_media_ssrc));
  memcpy(packet + 12, &network_packet_id, sizeof(network_packet_id));
  memcpy(packet + 14, &network_bitmask, sizeof(network_bitmask));
  return len;
}

int rtcp_get_fir(uint8_t* packet, int len, int* seqnr) {
  if (packet == NULL || len != 20 || seqnr == NULL)
    return -1;

  memset(packet, 0, len);
  RtcpHeader* rtcp = (RtcpHeader*)packet;
  *seqnr = *seqnr + 1;
  if (*seqnr < 0 || *seqnr >= 256)
    *seqnr = 0;

  rtcp->version = 2;
  rtcp->type = RTCP_PSFB;
  rtcp->rc = 4;
  rtcp->length = htons((len / 4) - 1);
  RtcpFb* rtcp_fb = (RtcpFb*)rtcp;
  RtcpFir* fir = (RtcpFir*)rtcp_fb->fci;
  fir->seqnr = htonl(*seqnr << 24);

  return 20;
}

// ---------------------------------------------------------------------------
// REMB (Receiver Estimated Maximum Bitrate)
//
// POR QUE EXISTE
// --------------
// OpenNOW para PS4 JAMAS enviaba REMB. Sin el, el codificador de NVIDIA no recibe ninguna
// estimacion de la capacidad de bajada del cliente y adopta un valor conservador: el sintoma es que
// el servidor baja la resolucion a 960x540 aunque la red este limpia (rtp gaps=0, reordered=0).
//
// REMB es la forma estandar (RFC 4585, RTCP_PSFB con FMT=15) de decirle al remitente "puedo
// recibir X kbps". Con el bitrate estimado reportado, el servidor puede subir bitrate y
// resolucion sin adivinar.
//
// El paquete se construye igual que los demas de este fichero: cabecera RTCP_PSFB (FMT=15),
// SSRC del que informa, SSRC del medio, un identificador unico y el bitrate en mantisa/exponente
// de 18 bits (segun el formato REMB).
int rtcp_get_remb(uint8_t* packet, int len, uint32_t sender_ssrc, uint32_t media_ssrc,
                  uint32_t bitrate_bps) {
  if (!packet || len < 24 || media_ssrc == 0)
    return -1;

  // Estructura RFC 4585 / draft-alvestrand-rmcat-remb-03 (24 bytes = 6 palabras de 32 bits):
  //   [0..3]   V=2, P=0, FMT=15, PT=206 (PSFB), length=5 ((24 / 4) - 1)
  //   [4..7]   SSRC of packet sender
  //   [8..11]  SSRC of media source (siempre 0 segun la especificacion REMB)
  //   [12..15] Unique identifier "REMB"
  //   [16]     Num SSRC = 1
  //   [17..19] BR Exp (6 bits MSB) | BR Mantissa (18 bits LSB)
  //   [20..23] SSRC feedback 0 = media_ssrc (big-endian)
  memset(packet, 0, 24);

  const uint32_t length_words = 5u;                     // 24 bytes -> (24 / 4) - 1 = 5
  packet[0] = (uint8_t)((2u << 6) | (15u & 0x1Fu));     // V=2, FMT=15
  packet[1] = (uint8_t)RTCP_PSFB;                       // 206
  packet[2] = (uint8_t)(length_words >> 8);
  packet[3] = (uint8_t)(length_words & 0xFFu);

  const uint32_t ssrc_be = htonl(sender_ssrc);
  memcpy(packet + 4, &ssrc_be, 4);
  // Bytes 8..11 deben ser 0 en REMB (media source SSRC va en el bloque feedback 20..23).
  memcpy(packet + 12, "REMB", 4);

  // Codificar el bitrate en 6 bits de exponente (MSB) + 18 bits de mantisa (LSB).
  uint64_t br = bitrate_bps;
  uint32_t exponent = 0;
  while (br > 0x3FFFFu && exponent < 63u) {
    br >>= 1;
    ++exponent;
  }
  if (br > 0x3FFFFu)
    br = 0x3FFFFu;
  const uint32_t mantissa = (uint32_t)br;
  const uint32_t br_bits = ((exponent & 0x3Fu) << 18) | (mantissa & 0x3FFFFu);
  packet[16] = 1u;                                      // num_ssrc = 1
  packet[17] = (uint8_t)((br_bits >> 16) & 0xFFu);
  packet[18] = (uint8_t)((br_bits >> 8) & 0xFFu);
  packet[19] = (uint8_t)(br_bits & 0xFFu);

  const uint32_t media_be = htonl(media_ssrc);
  memcpy(packet + 20, &media_be, 4);

  return 24;
}

int rtcp_extract_twcc_seq(const uint8_t* packet, size_t size, uint8_t ext_id, uint16_t* out_seq) {
  if (!packet || !out_seq || ext_id == 0 || size < 12)
    return 0;
  const uint8_t v = (packet[0] >> 6) & 0x03u;
  const uint8_t x = (packet[0] >> 4) & 0x01u;
  const uint8_t cc = packet[0] & 0x0Fu;
  if (v != 2 || x == 0)
    return 0;
  size_t off = 12u + (size_t)cc * 4u;
  if (off + 4u > size)
    return 0;
  const uint16_t profile = (uint16_t)((packet[off] << 8) | packet[off + 1]);
  const uint16_t ext_words = (uint16_t)((packet[off + 2] << 8) | packet[off + 3]);
  off += 4u;
  const size_t ext_end = off + (size_t)ext_words * 4u;
  if (ext_end > size)
    return 0;
  if (profile == 0xBEDEu) {
    while (off < ext_end) {
      const uint8_t hdr = packet[off++];
      if (hdr == 0u)
        continue;
      const uint8_t id = (hdr >> 4) & 0x0Fu;
      if (id == 15u)
        break;
      const size_t elen = (size_t)(hdr & 0x0Fu) + 1u;
      if (off + elen > ext_end)
        break;
      if (id == ext_id && elen == 2u) {
        *out_seq = (uint16_t)((packet[off] << 8) | packet[off + 1]);
        return 1;
      }
      off += elen;
    }
  } else if ((profile & 0xFFF0u) == 0x1000u) {
    while (off + 1u < ext_end) {
      const uint8_t id = packet[off++];
      if (id == 0u)
        continue;
      const size_t elen = packet[off++];
      if (off + elen > ext_end)
        break;
      if (id == ext_id && elen == 2u) {
        *out_seq = (uint16_t)((packet[off] << 8) | packet[off + 1]);
        return 1;
      }
      off += elen;
    }
  }
  return 0;
}

uint16_t rtcp_twcc_pending_count(const RtcpTwccState* st) {
  if (!st || !st->has_pending)
    return 0;
  const int16_t diff = (int16_t)(st->max_seq - st->base_seq);
  if (diff < 0 || diff >= RTCP_TWCC_WINDOW)
    return 0;
  return (uint16_t)(diff + 1);
}

void rtcp_twcc_record(RtcpTwccState* st, uint16_t seq, uint64_t arrival_us) {
  if (!st || st->ext_id == 0)
    return;
  if (!st->initialized || !st->has_pending) {
    memset(st->received, 0, sizeof(st->received));
    st->initialized = 1;
    st->has_pending = 1;
    st->base_seq = seq;
    st->max_seq = seq;
    st->received[0] = 1;
    st->arrival_us[0] = arrival_us;
    return;
  }
  const int16_t diff = (int16_t)(seq - st->base_seq);
  if (diff < 0) {
    if (diff > -RTCP_TWCC_WINDOW)
      return;  // Late duplicate/out-of-window packet already covered.
    memset(st->received, 0, sizeof(st->received));
    st->base_seq = seq;
    st->max_seq = seq;
    st->received[0] = 1;
    st->arrival_us[0] = arrival_us;
    return;
  }
  if (diff >= RTCP_TWCC_WINDOW) {
    memset(st->received, 0, sizeof(st->received));
    st->base_seq = seq;
    st->max_seq = seq;
    st->received[0] = 1;
    st->arrival_us[0] = arrival_us;
    return;
  }
  st->received[diff] = 1;
  st->arrival_us[diff] = arrival_us;
  if ((int16_t)(seq - st->max_seq) > 0)
    st->max_seq = seq;
}

int rtcp_get_twcc_feedback(uint8_t* packet, int len, uint32_t sender_ssrc, uint32_t media_ssrc,
                           RtcpTwccState* st) {
  if (!packet || !st || !st->has_pending || media_ssrc == 0)
    return -1;
  const uint16_t count = rtcp_twcc_pending_count(st);
  if (count == 0)
    return -1;

  uint64_t first_us = 0;
  int found_first = 0;
  for (uint16_t i = 0; i < count; ++i) {
    if (st->received[i]) {
      first_us = st->arrival_us[i];
      found_first = 1;
      break;
    }
  }
  if (!found_first)
    return -1;

  const uint32_t num_chunks = ((uint32_t)count + 6u) / 7u;
  const int header_and_chunks = 20 + (int)(num_chunks * 2u);
  if (len < header_and_chunks + 4)
    return -1;

  const uint64_t ref_time_64ms = (first_us / 64000ULL) & 0xFFFFFFULL;
  int64_t prev_us = (int64_t)(ref_time_64ms * 64000ULL);

  uint8_t* deltas = packet + header_and_chunks;
  int delta_len = 0;
  uint8_t symbols[RTCP_TWCC_WINDOW];
  memset(symbols, 0, count);

  for (uint16_t i = 0; i < count; ++i) {
    if (!st->received[i]) {
      symbols[i] = 0u;
      continue;
    }
    int64_t ticks = ((int64_t)st->arrival_us[i] - prev_us) / 250;
    if (ticks < -32768) ticks = -32768;
    if (ticks > 32767) ticks = 32767;
    if (ticks >= 0 && ticks <= 255) {
      if (header_and_chunks + delta_len + 1 + 4 > len)
        return -1;
      symbols[i] = 1u;
      deltas[delta_len++] = (uint8_t)ticks;
    } else {
      if (header_and_chunks + delta_len + 2 + 4 > len)
        return -1;
      symbols[i] = 2u;
      const int16_t d16 = (int16_t)ticks;
      deltas[delta_len++] = (uint8_t)((d16 >> 8) & 0xFF);
      deltas[delta_len++] = (uint8_t)(d16 & 0xFF);
    }
    prev_us += ticks * 250;
  }

  for (uint32_t c = 0; c < num_chunks; ++c) {
    uint16_t chunk = 0xC000u;  // Type=1 (Status Vector), Symbol Size=1 (2 bits per packet)
    for (uint32_t s = 0; s < 7u; ++s) {
      const uint32_t idx = c * 7u + s;
      const uint16_t sym = (idx < count) ? (uint16_t)(symbols[idx] & 0x03u) : 0u;
      chunk |= (uint16_t)(sym << (12u - s * 2u));
    }
    packet[20 + c * 2u] = (uint8_t)(chunk >> 8);
    packet[21 + c * 2u] = (uint8_t)(chunk & 0xFFu);
  }

  int total_len = header_and_chunks + delta_len;
  const int rem = total_len % 4;
  uint8_t pad_flag = 0u;
  if (rem != 0) {
    const int pad = 4 - rem;
    if (total_len + pad > len)
      return -1;
    memset(packet + total_len, 0, (size_t)pad);
    packet[total_len + pad - 1] = (uint8_t)pad;
    total_len += pad;
    pad_flag = 1u;
  }

  const uint16_t length_words = (uint16_t)((total_len / 4) - 1);
  packet[0] = (uint8_t)((2u << 6) | (pad_flag << 5) | (15u & 0x1Fu));  // V=2, P, FMT=15
  packet[1] = (uint8_t)RTCP_RTPFB;                                     // 205
  packet[2] = (uint8_t)(length_words >> 8);
  packet[3] = (uint8_t)(length_words & 0xFFu);

  const uint32_t ssrc_be = htonl(sender_ssrc);
  const uint32_t media_be = htonl(media_ssrc);
  memcpy(packet + 4, &ssrc_be, 4);
  memcpy(packet + 8, &media_be, 4);

  packet[12] = (uint8_t)(st->base_seq >> 8);
  packet[13] = (uint8_t)(st->base_seq & 0xFFu);
  packet[14] = (uint8_t)(count >> 8);
  packet[15] = (uint8_t)(count & 0xFFu);
  packet[16] = (uint8_t)((ref_time_64ms >> 16) & 0xFFu);
  packet[17] = (uint8_t)((ref_time_64ms >> 8) & 0xFFu);
  packet[18] = (uint8_t)(ref_time_64ms & 0xFFu);
  packet[19] = st->fb_pkt_count++;

  st->base_seq = (uint16_t)(st->max_seq + 1u);
  st->has_pending = 0;
  memset(st->received, 0, sizeof(st->received));
  return total_len;
}
RtcpRr rtcp_parse_rr(uint8_t* packet) {
  RtcpRr rtcp_rr;
  memcpy(&rtcp_rr.header, packet, sizeof(rtcp_rr.header));
  memcpy(&rtcp_rr.report_block[0], packet + 8, 6 * sizeof(uint32_t));

  return rtcp_rr;
}
