<?php
/**
 * @file
 * Verify of a static copies platform and of a static copy.
 *
 * The platform: its marker and its sites/ folder, and the panel's reporting
 * contract (packages with one profile, "static", and the static_copies
 * signal). It reports no sites: the panel's automatic import would register
 * a copy on the default database server and client, so a copy is registered
 * only by the task that makes it.
 *
 * A copy: its folders and their modes (the record stays 0700), and its
 * vhost, which the http service renders from the static templates. Nothing
 * walks the copy's pages: a copy holds only what its runs stored, which
 * the completeness check reads.
 */

/**
 * The packages structure of a static copies platform and of its copies.
 */
function _provision_static_packages($root) {
  $profile = new stdClass();
  $profile->name = 'static';
  $profile->short_name = 'static';
  $profile->filename = $root . '/boa-static-copies.info';
  $profile->project = 'static';
  $profile->version = '1';
  $profile->info = array(
    'name' => 'Static copy',
    'description' => 'Static copies of retiring sites',
    'version' => '1',
    'distribution_name' => 'Static copies',
  );
  $packages = array();
  $packages['base'] = array();
  $packages['base']['platforms'] = array(
    'static' => array(
      'short_name' => 'static',
      'version' => '1',
      'description' => dt('This platform holds static copies'),
    ),
  );
  $packages['base']['profiles']['static'] = $profile;
  $packages['profiles']['static'] = array();
  $packages['sites-all'] = array();
  return $packages;
}

/**
 * Implements drush_hook_provision_verify_validate().
 */
function drush_provision_static_provision_verify_validate() {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (d()->type === 'site') {
    provision_prepare_environment();
    provision_drupal_push_site();
    drush_errors_on();
  }
}

/**
 * Implements drush_hook_pre_COMMAND().
 */
function drush_provision_static_pre_provision_verify() {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (d()->type === 'platform') {
    // The platform drushrc renders into sites/all/drush/drushrc.php.
    foreach (array('/sites', '/sites/all', '/sites/all/drush') as $subdir) {
      $path = d()->root . $subdir;
      if (is_link($path)) {
        return drush_set_error('PROVISION_STATIC_PLATFORM_LINK', dt('@path is a link; a static copies platform holds none.', array('@path' => $path)));
      }
      if (!is_dir($path)) {
        provision_file()->mkdir($path)
          ->succeed('Created <code>@path</code>')
          ->fail('Could not create <code>@path</code>', 'DRUSH_PERM_ERROR');
      }
    }
  }
}

/**
 * Implements drush_hook_COMMAND().
 */
function drush_provision_static_provision_verify() {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (d()->type === 'platform') {
    provision_file()->writable(d()->root . '/sites')
      ->succeed('Sites directory @path is writable')
      ->fail('Sites directory @path is not writable', 'PROVISION_SITES_DIR_NOT_WRITABLE');
    drush_set_option('sites', array(), 'drupal');
    drush_set_option('packages', _scrub_object(_provision_static_packages(d()->root)), 'drupal');
    drush_set_option('profiles', array('static'), 'drupal');
    // The signal the panel keys on.
    drush_set_option('static_copies', '1', 'drupal');
    drush_log(dt('This platform holds static copies.'), 'info');
    provision_drupal_push_site();
  }
  elseif (d()->type === 'site') {
    if (!is_dir(d()->site_path) || is_link(d()->site_path)) {
      return drush_set_error('PROVISION_STATIC_SITE_MISSING', dt('No static copy at @path.', array('@path' => d()->site_path)));
    }
    if (!_provision_static_make_dirs(d()->site_path)) {
      return drush_set_error('PROVISION_STATIC_SITE_MODES', dt('Could not set the folders of the copy at @path to their modes.', array('@path' => d()->site_path)));
    }
    $meta = _provision_static_meta_read(d()->site_path);
    if (!empty($meta['source_uri'])) {
      drush_log(dt('Static copy of @uri, @state.', array(
        '@uri' => $meta['source_uri'],
        '@state' => !empty($meta['promoted']) ? dt('in its place') : dt('at a temporary name, closed to search engines'),
      )), 'ok');
    }
    drush_set_option('packages', _scrub_object(_provision_static_packages(d()->root)), 'site');
    provision_drupal_push_site(drush_get_option('override_slave_authority', FALSE));
  }
}

/**
 * Implements drush_hook_post_COMMAND().
 */
function drush_provision_static_post_provision_verify() {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (d()->type === 'site') {
    drush_set_option('installed', TRUE, 'site');
    // A copy is no code and no files store: no link under the client's
    // folder.
    _provision_client_delete_symlink();
  }
}
