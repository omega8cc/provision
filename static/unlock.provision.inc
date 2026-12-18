<?php
/**
 * @file
 * Unlock of a static copies platform: it holds no code to unlock.
 */

/**
 * Implements drush_hook_COMMAND_validate().
 */
function drush_provision_static_provision_unlock_validate() {
  if (!_provision_static_guard()) {
    return FALSE;
  }
}

/**
 * Implements drush_hook_provision_unlock().
 */
function drush_provision_static_provision_unlock() {
  if (!provision_platform_is_static(d())) {
    return;
  }
}
