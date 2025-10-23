//
// Copyright(c) 2024 ZettaScale Technology and others
//
// This program and the accompanying materials are made available under the
// terms of the Eclipse Public License v. 2.0 which is available at
// http://www.eclipse.org/legal/epl-2.0, or the Eclipse Distribution License
// v. 1.0 which is available at
// http://www.eclipse.org/org/documents/edl-v10.php.
//
// SPDX-License-Identifier: EPL-2.0 OR BSD-3-Clause
//

#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dds/dds.h"
#include "dds/ddsrt/log.h"

#include "LoggingDemo.h"

#define DEFAULT_SAMPLE_COUNT 5u

typedef enum role
{
  ROLE_UNSET = 0,
  ROLE_PUBLISHER,
  ROLE_SUBSCRIBER
} role_t;

static void print_usage(const char *program)
{
  fprintf(stderr,
      "Usage: %s (--publisher | --subscriber) [--domain <id>] [--samples <count>]\n",
      program);
}

static bool parse_int64_range(const char *value, int64_t min, int64_t max, int64_t *out)
{
  char *end = NULL;
  errno = 0;
  long long parsed = strtoll(value, &end, 10);
  if (errno != 0 || end == value || *end != '\0' || parsed < min || parsed > max)
  {
    return false;
  }

  *out = (int64_t)parsed;
  return true;
}

static int run_publisher(dds_entity_t participant, dds_entity_t topic, uint32_t sample_count)
{
  dds_entity_t writer = dds_create_writer(participant, topic, NULL, NULL);
  if (writer < 0)
  {
    DDS_ERROR("dds_create_writer: %s\n", dds_strretcode(-writer));
    return EXIT_FAILURE;
  }

  dds_return_t rc = dds_set_status_mask(writer, DDS_PUBLICATION_MATCHED_STATUS);
  if (rc != DDS_RETCODE_OK)
  {
    DDS_ERROR("dds_set_status_mask: %s\n", dds_strretcode(-rc));
    return EXIT_FAILURE;
  }

  DDS_INFO("[publisher] waiting for a subscriber to be discovered...\n");

  uint32_t status = 0;
  while (!(status & DDS_PUBLICATION_MATCHED_STATUS))
  {
    rc = dds_get_status_changes(writer, &status);
    if (rc != DDS_RETCODE_OK)
    {
      DDS_ERROR("dds_get_status_changes: %s\n", dds_strretcode(-rc));
      return EXIT_FAILURE;
    }
    dds_sleepfor(DDS_MSECS(20));
  }

  DDS_INFO("[publisher] matched with a subscriber, sending %" PRIu32 " sample(s)\n", sample_count);

  for (uint32_t i = 0; i < sample_count; ++i)
  {
    char text[64];
    LoggingDemo_Msg message;

    message.id = (int32_t)(i + 1);
    (void)snprintf(text, sizeof(text), "log-message-%" PRIu32, i + 1);
    message.text = text;

    DDS_INFO("[publisher] writing sample id=%" PRIi32 " text=\"%s\"\n", message.id, message.text);

    rc = dds_write(writer, &message);
    if (rc != DDS_RETCODE_OK)
    {
      DDS_ERROR("dds_write: %s\n", dds_strretcode(-rc));
      return EXIT_FAILURE;
    }

    dds_sleepfor(DDS_MSECS(200));
  }

  DDS_INFO("[publisher] completed transmission\n");
  return EXIT_SUCCESS;
}

static int run_subscriber(dds_entity_t participant, dds_entity_t topic, uint32_t sample_count)
{
  dds_qos_t *qos = dds_create_qos();
  dds_qset_reliability(qos, DDS_RELIABILITY_RELIABLE, DDS_SECS(10));

  dds_entity_t reader = dds_create_reader(participant, topic, qos, NULL);
  dds_delete_qos(qos);
  if (reader < 0)
  {
    DDS_ERROR("dds_create_reader: %s\n", dds_strretcode(-reader));
    return EXIT_FAILURE;
  }

  dds_return_t rc = dds_set_status_mask(reader, DDS_SUBSCRIPTION_MATCHED_STATUS);
  if (rc != DDS_RETCODE_OK)
  {
    DDS_ERROR("dds_set_status_mask: %s\n", dds_strretcode(-rc));
    return EXIT_FAILURE;
  }

  DDS_INFO("[subscriber] waiting for a publisher to be discovered...\n");

  uint32_t status = 0;
  while (!(status & DDS_SUBSCRIPTION_MATCHED_STATUS))
  {
    rc = dds_get_status_changes(reader, &status);
    if (rc != DDS_RETCODE_OK)
    {
      DDS_ERROR("dds_get_status_changes: %s\n", dds_strretcode(-rc));
      return EXIT_FAILURE;
    }
    dds_sleepfor(DDS_MSECS(20));
  }

  DDS_INFO("[subscriber] matched with a publisher, expecting %" PRIu32 " sample(s)\n", sample_count);

  LoggingDemo_Msg *sample = LoggingDemo_Msg__alloc();
  if (sample == NULL)
  {
    DDS_ERROR("LoggingDemo_Msg__alloc failed\n");
    return EXIT_FAILURE;
  }

  void *samples[1];
  dds_sample_info_t infos[1];
  samples[0] = sample;

  uint32_t received = 0;
  while (received < sample_count)
  {
    rc = dds_take(reader, samples, infos, 1, 1);
    if (rc < 0)
    {
      DDS_ERROR("dds_take: %s\n", dds_strretcode(-rc));
      LoggingDemo_Msg_free(samples[0], DDS_FREE_ALL);
      return EXIT_FAILURE;
    }

    if (rc > 0 && infos[0].valid_data)
    {
      LoggingDemo_Msg *msg = samples[0];
      DDS_INFO("[subscriber] received sample id=%" PRIi32 " text=\"%s\"\n",
          msg->id,
          (msg->text != NULL) ? msg->text : "(null)");
      ++received;
    }
    else
    {
      dds_sleepfor(DDS_MSECS(20));
    }
  }

  LoggingDemo_Msg_free(samples[0], DDS_FREE_ALL);
  DDS_INFO("[subscriber] received the expected number of samples\n");

  return EXIT_SUCCESS;
}

int main(int argc, char **argv)
{
  role_t role = ROLE_UNSET;
  dds_domainid_t domain_id = DDS_DOMAIN_DEFAULT;
  uint32_t sample_count = DEFAULT_SAMPLE_COUNT;
  int result = EXIT_SUCCESS;

  for (int i = 1; i < argc; ++i)
  {
    if (strcmp(argv[i], "--publisher") == 0)
    {
      role = ROLE_PUBLISHER;
    }
    else if (strcmp(argv[i], "--subscriber") == 0)
    {
      role = ROLE_SUBSCRIBER;
    }
    else if (strcmp(argv[i], "--domain") == 0)
    {
      if (i + 1 >= argc)
      {
        print_usage(argv[0]);
        return EXIT_FAILURE;
      }
      int64_t parsed = 0;
      if (!parse_int64_range(argv[++i], -1, INT32_MAX, &parsed))
      {
        print_usage(argv[0]);
        return EXIT_FAILURE;
      }
      if (parsed == -1)
      {
        domain_id = DDS_DOMAIN_DEFAULT;
      }
      else
      {
        domain_id = (dds_domainid_t)parsed;
      }
    }
    else if (strcmp(argv[i], "--samples") == 0)
    {
      if (i + 1 >= argc)
      {
        print_usage(argv[0]);
        return EXIT_FAILURE;
      }
      int64_t parsed = 0;
      if (!parse_int64_range(argv[++i], 1, INT32_MAX, &parsed))
      {
        print_usage(argv[0]);
        return EXIT_FAILURE;
      }
      sample_count = (uint32_t)parsed;
    }
    else
    {
      print_usage(argv[0]);
      return EXIT_FAILURE;
    }
  }

  if (role == ROLE_UNSET)
  {
    print_usage(argv[0]);
    return EXIT_FAILURE;
  }

  dds_set_log_mask(DDS_LC_FATAL | DDS_LC_ERROR | DDS_LC_WARNING | DDS_LC_INFO);

  DDS_INFO("Cyclone DDS logging enabled for fatal, error, warning and info categories\n");
  DDS_INFO("Application starting as %s (domain %" PRIu32 ", sample count %" PRIu32 ")\n",
      (role == ROLE_PUBLISHER) ? "publisher" : "subscriber",
      (uint32_t)domain_id,
      sample_count);

  dds_entity_t participant = dds_create_participant(domain_id, NULL, NULL);
  if (participant < 0)
  {
    DDS_FATAL("dds_create_participant: %s\n", dds_strretcode(-participant));
  }

  dds_entity_t topic = dds_create_topic(participant, &LoggingDemo_Msg_desc, "LoggingDemoTopic", NULL, NULL);
  if (topic < 0)
  {
    DDS_FATAL("dds_create_topic: %s\n", dds_strretcode(-topic));
  }

  if (role == ROLE_PUBLISHER)
  {
    result = run_publisher(participant, topic, sample_count);
  }
  else
  {
    result = run_subscriber(participant, topic, sample_count);
  }

  dds_return_t rc = dds_delete(participant);
  if (rc != DDS_RETCODE_OK)
  {
    DDS_ERROR("dds_delete: %s\n", dds_strretcode(-rc));
    result = EXIT_FAILURE;
  }

  DDS_INFO("Application exiting with status %d\n", result);
  return result;
}
