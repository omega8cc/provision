<?php

/**
 * @file
 *   Provision hooks for the clone command
 */

/**
 * Implements drush_hook_COMMAND_validate().
 *
 * A clone to a host name another account's site or the server's own config
 * serves is refused before the clone copies anything
 * (http_provision_names_free()).
 */
function drush_http_provision_clone_validate($new_name = NULL, $platform = NULL) {
  if (d()->type !== 'site' || is_null($new_name)) {
    return TRUE;
  }
  $uri = ltrim((string) $new_name, '@');
  $names = array($uri);
  $record = drush_sitealias_get_record('@' . $uri);
  if (is_array($record)) {
    if (!empty($record['uri']) && is_string($record['uri'])) {
      $names[] = $record['uri'];
    }
    if (!empty($record['aliases']) && is_array($record['aliases'])) {
      $names = array_merge($names, $record['aliases']);
    }
    if (!empty($record['redirection']) && is_string($record['redirection'])) {
      $names[] = $record['redirection'];
    }
  }
  return http_provision_names_free($names, 'clone');
}
