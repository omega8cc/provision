<?php
/**
 * @file
 * Provides the MySQL service driver.
 */

/**
 * The MySQL provision service.
 */
class Provision_Service_db_mysql extends Provision_Service_db_pdo {
  public $PDO_type = 'mysql';
  protected $safe_shell_exec_output = '';
  protected $has_port = TRUE;

  // Whether this server goes through the root database broker: NULL until
  // broker_mode() has read it, once per service.
  protected $broker_mode = NULL;
  // The broker's selftest answer, asked once per service.
  protected $broker_selftest = NULL;
  // The last broker call's refusal (code 0 when it succeeded) and its stderr,
  // where a dump or a load leaves its tool's own output.
  public $broker_error = array('code' => 0, 'reason' => '');
  protected $broker_stderr = '';

  function default_port() {
    $script_user = d('@server_master')->script_user;
    if (!$script_user) {
      $script_user = drush_get_option('script_user');
    }
    if (!$script_user && $server->script_user) {
      $script_user = $server->script_user;
    }
    $ctrlf = '/data/conf/' . $script_user . '_use_proxysql.txt';
    if (provision_file()->exists($ctrlf)->status()) {
      return 6033;
    }
    else {
      return 3306;
    }
  }

  /**
   * Whether this server's databases are handled by the root database broker.
   *
   * Once an account is switched on a box, its instance database user holds
   * rights on its own databases only, and everything that needs more --
   * creating, dropping and reserving databases, granting and revoking site
   * users, the verify probes, the fast dumps and loads -- goes through
   * /usr/local/bin/boa-dbctl, run by root through sudo. The switch is the
   * root-owned control file /data/conf/<account>_db_broker.txt: a regular
   * file no one else can write, whose server= line names this very server
   * context and whose rows= line passes the broker's own rule, so a file
   * the broker refuses never turns this side over. Every other server
   * context (an additional database server, a remote database head) keeps
   * the direct path. The account is the one this process runs as, never a
   * name read from a file the account owns. Read once per service. The
   * switch looks for this function's name in an account's copy of this file
   * before it turns the account over, so keep it. PHP 5.6-safe.
   */
  function broker_mode() {
    if (!is_null($this->broker_mode)) {
      return $this->broker_mode;
    }
    $this->broker_mode = FALSE;
    $conf_dir = '/data/conf';
    $root_uid = 0;
    if (!function_exists('posix_geteuid') || !function_exists('posix_getpwuid')) {
      return FALSE;
    }
    $pw = posix_getpwuid(posix_geteuid());
    if (!is_array($pw) || !isset($pw['name'])
      || preg_match('/^[A-Za-z0-9_-]{1,32}$/', $pw['name']) !== 1) {
      return FALSE;
    }
    $file = $conf_dir . '/' . $pw['name'] . '_db_broker.txt';
    clearstatcache();
    $stat = @lstat($file);
    if (!is_array($stat) || ($stat['mode'] & 0170000) !== 0100000
      || $stat['uid'] !== $root_uid || ($stat['mode'] & 022) !== 0) {
      return FALSE;
    }
    $contents = @file_get_contents($file, FALSE, NULL, 0, 4096);
    if (!is_string($contents)) {
      return FALSE;
    }
    // Read as the broker reads it: NUL bytes dropped (a shell variable holds
    // none), then the last server= and the last rows= line, each value the
    // rest of its line as written. rows= names the instance user's host rows
    // in use: at least one, split on commas and spaces, each passing the
    // broker's host rule, or the broker refuses every call.
    $contents = str_replace("\0", '', $contents);
    $named = '';
    $rows = '';
    foreach (explode("\n", $contents) as $line) {
      if (strpos($line, 'server=') === 0) {
        $named = (string) substr($line, 7);
      }
      elseif (strpos($line, 'rows=') === 0) {
        $rows = (string) substr($line, 5);
      }
    }
    $hosts = preg_split('/[, ]+/', $rows, -1, PREG_SPLIT_NO_EMPTY);
    $rows_ok = is_array($hosts) && count($hosts) > 0;
    foreach ((array) $hosts as $host) {
      if (preg_match('/^[A-Za-z0-9._%:-]{1,255}$/', $host) !== 1) {
        $rows_ok = FALSE;
      }
    }
    if ($rows_ok && preg_match('/^@[A-Za-z0-9_.-]{1,128}$/', $named) === 1
      && isset($this->server->name) && $named === $this->server->name) {
      $this->broker_mode = TRUE;
      drush_log(dt('Databases on @server go through the root database broker.', array('@server' => $named)), 'info');
    }
    return $this->broker_mode;
  }

  /**
   * Run one verb of the root database broker.
   *
   * Returns its stdout lines, the last being its "OK <verb> ..." line, or
   * FALSE. Every argument goes through escapeshellarg(), and a secret only
   * on stdin, never on the command line. A refusal ("ERR <code> <reason>"
   * on stderr) is logged at $level and kept in $this->broker_error; it never
   * sets a drush error here, so each caller keeps the severity the statement
   * it replaces had: a failed create, grant, dump or load fails the task,
   * while a revoke or a drop that warned and went on still does. ALRT lines
   * the broker prints are passed on as warnings. PHP 5.6-safe: proc_open()
   * takes a string command.
   */
  function broker_call($verb, $args = array(), $stdin = NULL, $level = 'warning') {
    $command = 'sudo --non-interactive /usr/local/bin/boa-dbctl';
    $this->broker_error = array('code' => 0, 'reason' => '');
    $this->broker_stderr = '';
    $command .= ' ' . escapeshellarg($verb);
    foreach ($args as $arg) {
      $command .= ' ' . escapeshellarg((string) $arg);
    }
    $pipes = array();
    $descriptorspec = array(
      0 => array('pipe', 'r'),
      1 => array('pipe', 'w'),
      2 => array('pipe', 'w'),
    );
    $process = proc_open($command, $descriptorspec, $pipes);
    if (!is_resource($process)) {
      $this->broker_error = array('code' => -1, 'reason' => 'the broker could not be started');
      drush_log(dt('Database broker @verb: @reason.', array('@verb' => $verb, '@reason' => $this->broker_error['reason'])), $level);
      return FALSE;
    }
    if (!is_null($stdin)) {
      fwrite($pipes[0], $stdin);
    }
    fclose($pipes[0]);
    // Both pipes drained together, as safe_shell_exec() does: a dump or a
    // load writes its tool's output to stderr while stdout stays open.
    $output = array(1 => '', 2 => '');
    stream_set_blocking($pipes[1], 0);
    stream_set_blocking($pipes[2], 0);
    $open = array(1 => TRUE, 2 => TRUE);
    while ($open[1] || $open[2]) {
      $read = array();
      if ($open[1]) { $read[1] = $pipes[1]; }
      if ($open[2]) { $read[2] = $pipes[2]; }
      $write = NULL;
      $except = NULL;
      if (stream_select($read, $write, $except, 5) === FALSE) {
        break;
      }
      foreach ($read as $idx => $stream) {
        $chunk = fread($stream, 8192);
        if ($chunk === FALSE || $chunk === '') {
          if (feof($stream)) {
            $open[$idx] = FALSE;
          }
        }
        else {
          $output[$idx] .= $chunk;
        }
      }
    }
    fclose($pipes[1]);
    fclose($pipes[2]);
    $status = proc_close($process);
    $this->broker_stderr = $output[2];
    // The broker's own ALRT and INFO lines reach the task's log, as the
    // direct path's warnings and notices do (a dump passed after its retried
    // table flush says so here, not only in the broker's own log).
    foreach (explode("\n", $output[2]) as $line) {
      if (strpos($line, 'ALRT: ') === 0) {
        drush_log(dt('Database broker: @msg', array('@msg' => $this->broker_clean(substr($line, 6)))), 'warning');
      }
      elseif (strpos($line, 'INFO: ') === 0) {
        drush_log(dt('Database broker: @msg', array('@msg' => $this->broker_clean(substr($line, 6)))), 'notice');
      }
    }
    $lines = ($output[1] === '') ? array() : explode("\n", rtrim($output[1], "\n"));
    $last = count($lines) ? $lines[count($lines) - 1] : '';
    if ($status === 0 && ($last === 'OK ' . $verb || strpos($last, 'OK ' . $verb . ' ') === 0)) {
      return $lines;
    }
    $matches = array();
    if (preg_match_all('/^ERR ([0-9]+) ?(.*)$/m', $output[2], $matches)) {
      $i = count($matches[1]) - 1;
      $this->broker_error = array('code' => (int) $matches[1][$i], 'reason' => $this->broker_clean($matches[2][$i]));
    }
    else {
      $first = trim(strtok($output[2], "\n"));
      $this->broker_error = array('code' => ($status === 0) ? -1 : $status, 'reason' => ($first === '') ? 'no answer' : $this->broker_clean($first));
    }
    drush_log(dt('Database broker @verb: ERR @code @reason', array('@verb' => $verb, '@code' => $this->broker_error['code'], '@reason' => $this->broker_error['reason'])), $level);
    return FALSE;
  }

  /**
   * A line from the broker fit for a log: printable ASCII only, bounded.
   */
  function broker_clean($text) {
    return substr(preg_replace('/[^\x20-\x7E]/', '?', (string) $text), 0, 300);
  }

  /**
   * The last broker refusal for a task error: its ERR line, then the last
   * lines a dump or a load's tool wrote.
   */
  function broker_failure() {
    $text = 'ERR ' . $this->broker_error['code'] . ' ' . $this->broker_error['reason'];
    $tail = array();
    foreach (explode("\n", $this->broker_stderr) as $line) {
      if ($line !== '' && strpos($line, 'ERR ') !== 0) {
        $tail[] = $this->broker_clean($line);
      }
    }
    if (count($tail)) {
      $text .= "\n" . implode("\n", array_slice($tail, -20));
    }
    return $text;
  }

  /**
   * One answer of the broker's verify probes ('create', 'grant' or
   * 'utf8mb4'): its selftest makes and drops the account's probe database
   * and probe user and the utf8mb4 test table, once per service.
   */
  function broker_selftest($probe) {
    if (is_null($this->broker_selftest)) {
      $this->broker_selftest = array();
      $lines = $this->broker_call('selftest');
      $matches = array();
      if ($lines !== FALSE
        && preg_match('/^OK selftest create=(ok|fail) grant=(ok|fail) utf8mb4=(ok|no)$/', $lines[count($lines) - 1], $matches) === 1) {
        $this->broker_selftest = array(
          'create' => ($matches[1] === 'ok'),
          'grant' => ($matches[2] === 'ok'),
          'utf8mb4' => ($matches[3] === 'ok'),
        );
      }
    }
    return !empty($this->broker_selftest[$probe]);
  }

  function drop_database($name) {
    if ($this->broker_mode()) {
      // The broker drops the database, takes the instance user's grant on
      // it and the name's registry entry.
      return ($this->broker_call('drop', array('--', $name)) !== FALSE);
    }
    return $this->query("DROP DATABASE `%s`", $name);
  }

  function create_database($name) {
    if ($this->broker_mode()) {
      // The broker creates the database on the account's reserved (or a
      // free) name, after taking every grant a dropped database of that
      // name left behind, and grants the instance user on it.
      return ($this->broker_call('create', array('--', $name)) !== FALSE);
    }
    return $this->query("CREATE DATABASE `%s`", $name);
  }

  /**
   * In broker mode a database exists when its schema does, or when a
   * registry entry holds the name: a name another account reserved is not
   * free either.
   */
  function database_exists($name) {
    if ($this->broker_mode()) {
      $lines = $this->broker_call('exists', array('--', $name));
      return ($lines !== FALSE && $lines[count($lines) - 1] === 'OK exists ' . $name . ' yes');
    }
    return parent::database_exists($name);
  }

  /**
   * In broker mode a name is free when the broker reserves it for this
   * account: no schema, no login of that name, no other user's pattern
   * grant matching it, and no other account's entry. NULL when the broker
   * cannot tell, so the name search stops instead of trying a hundred more.
   */
  function name_is_free($name) {
    if (!$this->broker_mode()) {
      return parent::name_is_free($name);
    }
    if ($this->broker_call('reserve', array('--', $name), NULL, 'info') !== FALSE) {
      return TRUE;
    }
    // 4 taken, 2 a name the broker never hands out: try the next one.
    if ($this->broker_error['code'] === 4 || $this->broker_error['code'] === 2) {
      return FALSE;
    }
    drush_log(dt('The database broker could not reserve @name: ERR @code @reason', array('@name' => $name, '@code' => $this->broker_error['code'], '@reason' => $this->broker_error['reason'])), 'warning');
    return NULL;
  }

  /**
   * Whether a login of this name exists on this server, on any host.
   *
   * Asked over this service's own connection, so it reads the server the
   * site uses, remote ones included. A server that refuses the read answers
   * FALSE with a warning: the name is then checked against databases only,
   * as before this check existed. PHP 5.6-safe.
   */
  function user_exists($name) {
    $this->ensure_connected();
    $result = $this->conn ? $this->query("SELECT 1 FROM mysql.user WHERE User = '%s' LIMIT 1", $name) : FALSE;
    if (!$result) {
      drush_log(dt('Could not read the database logins on this server, so @name was checked against databases only.', array('@name' => $name)), 'warning');
      return FALSE;
    }
    if ($result->fetch()) {
      drush_log(dt('A database login named @name already exists, so the name is taken.', array('@name' => $name)), 'info');
      return TRUE;
    }
    return FALSE;
  }

  /**
   * The host part of an existing login named $name, for a DEFINER.
   *
   * Read over this service's own connection, so it is the server the site
   * uses. Every host the site's user is granted from carries the same rights
   * on its database; 'localhost' is taken when it is one of them, so the
   * choice does not depend on the order the server lists them in. FALSE when
   * there is no such login or the read is refused. PHP 5.6-safe.
   */
  function definer_host($name) {
    $this->ensure_connected();
    $result = $this->conn ? $this->query("SELECT Host FROM mysql.user WHERE User = '%s' ORDER BY (Host = 'localhost') DESC, Host LIMIT 1", $name) : FALSE;
    if (!$result) {
      return FALSE;
    }
    $row = $result->fetch();
    if (!$row || !isset($row['Host'])) {
      return FALSE;
    }
    return (string) $row['Host'];
  }

  /**
   * The version this server reports (SELECT VERSION()), or FALSE.
   *
   * Read over this service's own connection, so it is the server the site
   * uses, remote ones included. FALSE when the read is refused. PHP
   * 5.6-safe.
   */
  function server_version() {
    $this->ensure_connected();
    $result = $this->conn ? $this->query("SELECT VERSION()") : FALSE;
    if (!$result) {
      return FALSE;
    }
    $row = $result->fetch();
    if (!$row || !isset($row[0])) {
      return FALSE;
    }
    return (string) $row[0];
  }

  /**
   * A verify-probe database name scoped to this account.
   *
   * The create and grant probes below build a throwaway database (and, for the
   * grant probe, a throwaway user), test it and drop it. The name used to be
   * the single shared 'site_tmp_test' for every account on the server, so two
   * accounts running a server verify at the same time raced: one account's
   * drop removed the database the other was still probing, turning a healthy
   * verify into a spurious PROVISION_CREATE_DB_FAILED, and the shared probe
   * user was granted and revoked by both at once. Scoping the name to the
   * account's own system user removes the collision while staying self-healing
   * - a fixed per-account name, not a uniqid that would orphan the database on
   * an interrupted probe. Falls back to the shared name when the script user
   * is unknown. PHP 5.6-safe.
   */
  function verify_probe_db_name() {
    $base = drush_get_option('aegir_db_prefix', 'site_') . 'tmp_test';
    $script_user = d('@server_master')->script_user;
    if (!$script_user) {
      $script_user = drush_get_option('script_user');
    }
    if (!$script_user && isset($this->server->script_user)) {
      $script_user = $this->server->script_user;
    }
    if ($script_user) {
      $suffix = preg_replace('/[^A-Za-z0-9_]/', '', $script_user);
      // The grant probe's user is this name plus '_user', and MySQL caps a
      // user name at 32 characters: a longer account name takes a short
      // fixed hash of itself instead, still one name per account.
      if (strlen($base . '_' . $suffix . '_user') > 32) {
        $suffix = substr(md5($script_user), 0, 8);
      }
      $base .= '_' . $suffix;
    }
    return $base;
  }

  function can_create_database() {
    if ($this->broker_mode()) {
      return $this->broker_selftest('create');
    }
    $test = $this->verify_probe_db_name();
    $this->create_database($test);

    if ($this->database_exists($test)) {
      if (!$this->drop_database($test)) {
        drush_log(dt("Failed to drop database @dbname", array('@dbname' => $test)), 'warning');
      }
      return TRUE;
    }
    return FALSE;
  }

  /**
   * Verifies that provision can grant privileges to a user on a database.
   *
   * @return
   *   TRUE if the check was successful.
   */
  function can_grant_privileges() {
    if ($this->broker_mode()) {
      return $this->broker_selftest('grant');
    }
    $dbname   = $this->verify_probe_db_name();
    $this->create_database($dbname);
    $user     = $dbname . '_user';
    $password = $dbname . '_password';
    $host     = 'localhost';
    $status = $this->grant($dbname, $user, $password, $host);
    $this->revoke($dbname, $user, $host);
    $this->drop_database($dbname);
    return $status;
  }

  function grant($name, $username, $password, $host = '') {
    if (provision_file()->exists('/data/conf/clstr.cnf')->status()) {
      $host = '%';
    }
    $host = ($host) ? $host : '%';

    if ($this->broker_mode()) {
      // The broker does what grant_privileges() does below, on this host and
      // on 127.0.0.1: the user created when missing, its password set (read
      // from stdin), ALL PRIVILEGES on the escaped name, and a pattern grant
      // on the plain name taken away. ProxySQL boxes are never in broker mode.
      return ($this->broker_call('grant', array('--', $name, $username, $host), $password . "\n") !== FALSE);
    }

    if ($host != "127.0.0.1") {
      $extra_host = "127.0.0.1";
      $this->grant_privileges($name, $username, $password, $extra_host);
    }

    // Support for ProxySQL integration
    if ($name && $this->server->db_port == '6033') {
      if (is_readable('/opt/tools/drush/proxysql_adm_pwd.inc')) {
        include('/opt/tools/drush/proxysql_adm_pwd.inc');
        $proxysqlc = "SELECT hostgroup_id,hostname,port,status FROM mysql_servers;";
        // The admin password rides -p and the site password the SQL: run masked.
        $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
        provision_shell_exec_secret($command, array($prxy_adm_paswd, $password));
        if (preg_match("/Access denied for user 'admin'@'([^']*)'/", implode('', drush_shell_exec_output()), $match)) {
          drush_log(dt("Failed to add @name to ProxySQL", array('@name' => $name)), 'warning');
        }
        elseif (preg_match("/Host '([^']*)' is not allowed to connect to/", implode('', drush_shell_exec_output()), $match)) {
          drush_log(dt("Failed to add @name to ProxySQL", array('@name' => $name)), 'warning');
        }
        else {
          $proxysqlc = "DELETE FROM mysql_users where username='" . $name . "';";
          $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
          provision_shell_exec_secret($command, array($prxy_adm_paswd, $password));

          $proxysqlc = "INSERT INTO mysql_users (username,password,default_hostgroup) VALUES ('" . $name . "','" . $password . "',10);";
          $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
          provision_shell_exec_secret($command, array($prxy_adm_paswd, $password));

          $proxysqlc = "LOAD MYSQL USERS TO RUNTIME;";
          $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
          provision_shell_exec_secret($command, array($prxy_adm_paswd, $password));

          $proxysqlc = "SAVE MYSQL USERS FROM RUNTIME;";
          $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
          provision_shell_exec_secret($command, array($prxy_adm_paswd, $password));

          $proxysqlc = "SAVE MYSQL USERS TO DISK;";
          $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
          provision_shell_exec_secret($command, array($prxy_adm_paswd, $password));

          $proxysqlc = "DELETE FROM mysql_query_rules where username='" . $name . "';";
          $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
          provision_shell_exec_secret($command, array($prxy_adm_paswd, $password));

          $proxysqlc = "INSERT INTO mysql_query_rules (username,destination_hostgroup,active) values ('" . $name . "',10,1);";
          $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
          provision_shell_exec_secret($command, array($prxy_adm_paswd, $password));

          $proxysqlc = "INSERT INTO mysql_query_rules (username,destination_hostgroup,active) values ('" . $name . "',11,1);";
          $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
          provision_shell_exec_secret($command, array($prxy_adm_paswd, $password));

          $proxysqlc = "LOAD MYSQL QUERY RULES TO RUNTIME;";
          $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
          provision_shell_exec_secret($command, array($prxy_adm_paswd, $password));

          $proxysqlc = "SAVE MYSQL QUERY RULES TO DISK;";
          $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
          provision_shell_exec_secret($command, array($prxy_adm_paswd, $password));
        }
      }
    }

    return $this->grant_privileges($name, $username, $password, $host);
  }

  /**
   * Keep a site's own login out of its database while an admin login loads it.
   *
   * The new site's drushrc.php and settings.php already name this database and
   * login, so a Drush started by alias during the load bootstraps on the half
   * loaded tables, and a row it writes can fail the load on a duplicate key.
   * Locking refuses the connection and nothing else: the grants stay, and the
   * account stays a valid definer for the stored objects the load creates.
   * Best effort: a lock refused leaves the load as it was before this existed.
   *
   * @return array
   *   The host rows locked, for release_site_login().
   */
  function hold_site_login($username, $loader) {
    $held = array();
    // A master_db with no admin pair loads as the site's own login, which must
    // keep connecting, and the broker keeps logins to itself.
    if (empty($username) || $username === $loader || $this->broker_mode()) {
      return $held;
    }
    $rows = $this->query("SELECT Host FROM mysql.user WHERE User = '%s'", $username);
    if (!$rows) {
      drush_log(dt('Could not read the hosts of @user, so its login stays open during the load.', array('@user' => $username)), 'notice');
      return $held;
    }
    $hosts = array();
    while ($row = $rows->fetch()) {
      $hosts[] = $row['Host'];
    }
    foreach ($hosts as $host) {
      if ($this->query("ALTER USER `%s`@`%s` ACCOUNT LOCK", $username, $host)) {
        $held[] = $host;
      }
      else {
        drush_log(dt('Could not lock the login @user on @host during the load.', array('@user' => $username, '@host' => $host)), 'notice');
      }
    }
    return $held;
  }

  /**
   * Give back the login hold_site_login() held. A login left locked is a site
   * that cannot connect, so a refused unlock fails the task, whose rollback
   * drops the database and the login.
   */
  function release_site_login($username, $held) {
    // The session sat idle through the load, and a load longer than the
    // server's wait_timeout finds it closed: drop it, so the unlock and what
    // follows, a rollback too, open a fresh one through ensure_connected().
    $this->close();
    $released = TRUE;
    foreach ($held as $host) {
      if (!$this->query("ALTER USER `%s`@`%s` ACCOUNT UNLOCK", $username, $host)) {
        drush_set_error('PROVISION_DB_IMPORT_FAILED', dt('Could not unlock the login @user on @host after the load.', array('@user' => $username, '@host' => $host)));
        $released = FALSE;
      }
    }
    return $released;
  }

  /**
   * Unlock this site's login if hold_site_login() left it locked. A task killed
   * during its load never reaches the release, and the site then cannot connect,
   * nor be backed up. Nothing else in BOA locks a site's login, so a lock found
   * here is that one, unless its load is still running: myloader outlives a
   * killed task, and a task past the runner lock's limit has another run beside
   * it. A Verify or a files-only Backup that needs no database must not fail on
   * a server that is down, so the connect is a quiet one.
   *
   * @return bool
   *   FALSE while the load still runs, TRUE otherwise.
   */
  function release_stale_site_login() {
    $username = drush_get_option('db_user', '', 'site');
    if (empty($username) || $this->broker_mode()) {
      return TRUE;
    }
    if (!$this->conn && !$this->connect(TRUE)) {
      return TRUE;
    }
    $hosts = array();
    // MariaDB's mysql.user has no account_locked column: from 10.4 a lock is
    // the account_locked key of mysql.global_priv's JSON, which JSON_VALUE()
    // reads as 1, and before 10.4 an account cannot be locked at all.
    $version = $this->server_version();
    if ($version !== FALSE && stripos($version, 'mariadb') !== FALSE) {
      if (preg_match('/(\d+\.\d+)\.\d+-mariadb/i', $version, $m) && version_compare($m[1], '10.4', '<')) {
        return TRUE;
      }
      $rows = $this->query("SELECT Host FROM mysql.global_priv WHERE User = '%s' AND JSON_VALUE(Priv, '\$.account_locked') = 1", $username);
    }
    else {
      $rows = $this->query("SELECT Host FROM mysql.user WHERE User = '%s' AND account_locked = 'Y'", $username);
    }
    if ($rows) {
      while ($row = $rows->fetch()) {
        $hosts[] = $row['Host'];
      }
    }
    if (!$hosts) {
      return TRUE;
    }
    // By the login a load runs as, never by anything else sitting in the database:
    // the nightly dump there, as root, must not keep a site down.
    $loading = $this->query("SELECT ID FROM information_schema.PROCESSLIST WHERE DB = '%s' AND USER = '%s' AND ID <> CONNECTION_ID() LIMIT 1", drush_get_option('db_name', '', 'site'), $this->creds['user']);
    if ($loading && $loading->fetch()) {
      drush_log(dt('The login @user stays locked: its database is still being loaded.', array('@user' => $username)), 'warning');
      return FALSE;
    }
    drush_log(dt('A load that did not finish left the login @user locked: unlocking it. Its database may be incomplete, so check the site or run its Migrate again.', array('@user' => $username)), 'warning');
    $this->release_site_login($username, $hosts);
    return TRUE;
  }

  function create_user($username, $host) {
    $statement = "CREATE USER IF NOT EXISTS `%s`@`%s`";
    return $this->query($statement, $username, $host);
  }

  function alter_user($username, $host, $password) {
    $statement = "ALTER USER `%s`@`%s` IDENTIFIED BY '%s'";
    return $this->query($statement, $username, $host, $password);
  }

  function grant_privileges($name, $username, $password, $host) {
    $user_created = $this->create_user($username, $host);
    $user_altered = $this->alter_user($username, $host, $password);
    if (!$user_created) {
      drush_log(dt("Failed to create db_user @name", array('@name' => $username)), 'error');
      return $user_created;
    }
    if (!$user_altered) {
      drush_log(dt("Failed to alter db_user @name", array('@name' => $username)), 'error');
      return $user_altered;
    }

    // MySQL did this to us. https://github.com/drush-ops/drush/issues/5368#issuecomment-1405209770
    //
    // MySQL reads _ and % in the ON clause as LIKE wildcards, so an unescaped
    // name grants on a PATTERN of databases rather than on the one named: a
    // grant on `site_0` also covers `siteX0` for any X. suggest_db_name() mints
    // exactly those names, appending _<n> whenever a 16-character truncation
    // collides, so the wildcard lands on real BOA databases -- and here it is
    // ALL PRIVILEGES, not just SELECT. Verified on Percona 5.7.44 and 8.4.10.
    //
    // Interpolated rather than passed as %s: query() renders %s through
    // PDO::quote(), whose MySQL escaping doubles the backslash, and a grant on
    // `site\\_0` names a database with a literal backslash and confers nothing
    // at all (measured). Only names that are already plain identifiers take this
    // path; anything else keeps the previous behaviour untouched.
    if (preg_match('/^[A-Za-z0-9_]+$/', $name) !== 1) {
      $statement = "GRANT ALL PRIVILEGES ON `%s`.* TO `%s`@`%s`";
      return $this->query($statement, $name, $username, $host);
    }

    $escaped = str_replace(array('_', '%'), array('\_', '\%'), $name);
    $statement = "GRANT ALL PRIVILEGES ON `" . $escaped . "`.* TO `%s`@`%s`";
    $granted = $this->query($statement, $username, $host);

    // Converge: a site created before this escaping existed still holds the old
    // pattern grant, and adding the literal one does not take it away. Drop it
    // once its replacement is in place, so existing sites heal on their next
    // verify instead of keeping the wildcard for the life of the database.
    if ($granted && $escaped !== $name) {
      $this->revoke_wildcard_db_grant($name, $username, $host);
    }

    return $granted;
  }

  /**
   * Drop a pre-escaping wildcard grant, once its literal replacement exists.
   *
   * Matches the UNESCAPED spelling only: the escaped grant reads back with a
   * backslash, so it can never match this pattern and is never revoked here.
   */
  function revoke_wildcard_db_grant($name, $username, $host) {
    if (preg_match('/^[A-Za-z0-9_]+$/', $name) !== 1) {
      return;
    }
    $grants = $this->query("SHOW GRANTS FOR `%s`@`%s`", $username, $host);
    if (!$grants) {
      return;
    }
    $found = FALSE;
    while ($row = $grants->fetch()) {
      $statement = array_pop($row);
      if (preg_match('/^GRANT .+ ON `' . preg_quote($name, '/') . '`\.\* /', $statement) === 1) {
        $found = TRUE;
        break;
      }
    }
    if (!$found) {
      return;
    }
    $revoked = $this->query("REVOKE ALL PRIVILEGES ON `" . $name . "`.* FROM `%s`@`%s`", $username, $host);
    if ($revoked) {
      drush_log(dt("Replaced the wildcard grant on @name with an exact one for @user", array('@name' => $name, '@user' => $username)), 'notice');
    }
    else {
      drush_log(dt("Could not drop the wildcard grant on @name for @user; the exact grant is in place alongside it", array('@name' => $name, '@user' => $username)), 'warning');
    }
  }

  /**
   * Remove a dropped account's ProxySQL registration.
   *
   * Accounts register in ProxySQL under the DATABASE name at grant time, so a
   * dropped account leaves under the same key: $name here is the database, not
   * the sql username, matching the grant-time INSERT in grant(). Runs before
   * each DROP USER site in revoke(); the DELETE-flavoured statements are
   * idempotent, so a shared registration cleaned once per dropping host costs
   * nothing. A no-op off ProxySQL boxes.
   */
  function proxysql_cleanup($name) {
    if (!$name || $this->server->db_port != '6033') {
      return;
    }
    if (!is_readable('/opt/tools/drush/proxysql_adm_pwd.inc')) {
      return;
    }
    include('/opt/tools/drush/proxysql_adm_pwd.inc');
    // The admin password rides -p on every command below: run them masked.
    $proxysqlc = "SELECT hostgroup_id,hostname,port,status FROM mysql_servers;";
    $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
    provision_shell_exec_secret($command, array($prxy_adm_paswd));
    if (preg_match("/Access denied for user 'admin'@'([^']*)'/", implode('', drush_shell_exec_output()), $match)) {
      drush_log(dt("REVOKE/PXY: Failed to delete @name in ProxySQL", array('@name' => $name)), 'warning');
    }
    elseif (preg_match("/Host '([^']*)' is not allowed to connect to/", implode('', drush_shell_exec_output()), $match)) {
      drush_log(dt("REVOKE/PXY: Failed to delete @name in ProxySQL", array('@name' => $name)), 'warning');
    }
    else {
      $proxysqlc = "DELETE FROM mysql_users where username='" . $name . "';";
      $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
      provision_shell_exec_secret($command, array($prxy_adm_paswd));

      $proxysqlc = "LOAD MYSQL USERS TO RUNTIME;";
      $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
      provision_shell_exec_secret($command, array($prxy_adm_paswd));

      $proxysqlc = "SAVE MYSQL USERS FROM RUNTIME;";
      $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
      provision_shell_exec_secret($command, array($prxy_adm_paswd));

      $proxysqlc = "SAVE MYSQL USERS TO DISK;";
      $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
      provision_shell_exec_secret($command, array($prxy_adm_paswd));

      $proxysqlc = "DELETE FROM mysql_query_rules where username='" . $name . "';";
      $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
      provision_shell_exec_secret($command, array($prxy_adm_paswd));

      $proxysqlc = "LOAD MYSQL QUERY RULES TO RUNTIME;";
      $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
      provision_shell_exec_secret($command, array($prxy_adm_paswd));

      $proxysqlc = "SAVE MYSQL QUERY RULES TO DISK;";
      $command = sprintf('mysql -u admin -h %s -P %s -p%s -e %s', '127.0.0.1', '6032', $prxy_adm_paswd, escapeshellarg($proxysqlc));
      provision_shell_exec_secret($command, array($prxy_adm_paswd));
    }
  }

  /**
   * Revoke table, column and routine level grants on a destroyed database.
   *
   * Each row arrives verbatim from SHOW GRANTS, already matched to the
   * destroyed database by the caller. The REVOKE is the stored row
   * transformed in place -- GRANT to REVOKE, the TO clause to FROM, and a
   * WITH GRANT OPTION suffix taken back either as one more member of a
   * named privilege list or, for ALL PRIVILEGES, as its own statement
   * first -- so only privileges the server itself reported are revoked,
   * spelled exactly as stored, and a no-such-grant error (1147) is
   * impossible by construction.
   * Grant table rows survive DROP DATABASE and these REVOKEs still clear
   * them, so running after the database is gone -- the order
   * destroy_site_database() calls in -- is safe. Verified on Percona 5.7.44
   * and 8.4.10, whose row shapes differ: 5.7 quotes the account with single
   * quotes and leaves column lists bare, 8.x backticks both; both merge a
   * table's table and column privileges into one row, which the verbatim
   * privilege list clears in one statement. A row the transform cannot
   * parse is left in place and counted, never guessed at: revoking beyond
   * what SHOW GRANTS confirmed is how the wrong grant gets revoked. Returns
   * the number of rows left unrevoked; the caller keeps the account
   * whenever that is non-zero.
   *
   * $name is the destroyed database's verbatim name, never the LIKE-escaped
   * spelling: that equivalence exists at `db`.* scope alone, while one
   * level down the stored name is literal, so an escaped-spelling object
   * row can only ever belong to a different database whose name literally
   * carries the backslash, and revoking it here would cross databases.
   */
  function revoke_object_grants($object_rows, $name, $username, $host) {
    $kept = 0;
    // A backtick-quoted identifier as SHOW GRANTS prints it: an identifier
    // containing a backtick carries it doubled, and the doubled form must
    // ride into the REVOKE unchanged to name the same object.
    $ident = '`(?:[^`]|``)+`';
    $pattern = '/^GRANT (.+) ON ((?:PROCEDURE |FUNCTION )?`'
      . preg_quote($name, '/') . '`\.' . $ident . ') TO '
      . '(?:\'[^\']+\'|' . $ident . ')@(?:\'[^\']*\'|' . $ident . ')'
      . '( WITH GRANT OPTION)?$/';
    foreach ($object_rows as $grant_statement) {
      if (!preg_match($pattern, $grant_statement, $match)) {
        $kept++;
        continue;
      }
      $revoke_queries = array();
      $privileges = $match[1];
      if (isset($match[3]) && $match[3] !== '') {
        if ($privileges === 'ALL PRIVILEGES') {
          // REVOKE accepts the ALL PRIVILEGES, GRANT OPTION pair only in
          // its global FROM-only form; at object scope the pair is a parse
          // error (1064) on both engines, so the grant option goes first,
          // alone, and the privileges follow.
          $revoke_queries[] = sprintf(
            "REVOKE GRANT OPTION ON %s FROM `%s`@`%s`",
            $match[2],
            $username,
            $host
          );
        }
        else {
          // A named privilege list takes GRANT OPTION as one more member.
          $privileges .= ', GRANT OPTION';
        }
      }
      $revoke_queries[] = sprintf(
        "REVOKE %s ON %s FROM `%s`@`%s`",
        $privileges,
        $match[2],
        $username,
        $host
      );
      foreach ($revoke_queries as $revoke_query) {
        // query() rescans every statement for %d/%s/%%/%f/%b tokens even
        // with no arguments to fill them, and identifiers echoed verbatim
        // from SHOW GRANTS may carry such byte pairs; doubling every
        // percent here lets the rescan collapse it back, so the executed
        // statement is byte-identical to the built one.
        if (!$this->query(str_replace('%', '%%', $revoke_query))) {
          $kept++;
          break;
        }
      }
    }
    return $kept;
  }

  function revoke($name, $username, $host = '') {
    if ($this->broker_mode()) {
      // Every host row of the user, as below, whatever $host is: the
      // broker revokes its grants on this database as stored, both
      // spellings and per object, and drops a row left holding nothing.
      return ($this->broker_call('revoke', array('--', $name, $username)) !== FALSE);
    }

    // Define the desired hosts
    if (provision_file()->exists('/data/conf/clstr.cnf')->status()) {
      $desired_hosts = ['%', '127.0.0.1', 'localhost'];
    }
    else {
      $desired_hosts = ['127.0.0.1', 'localhost'];
    }

    // Fetch all host entries for the user. The column is spelled the way the
    // table defines it on purpose: on MariaDB 10.4+ mysql.user is a view, and
    // a view labels an unaliased column by its own definition, so a lower-case
    // "SELECT host" comes back keyed 'Host' there and $row['host'] is NULL,
    // which lets every stray host row survive the revoke. MySQL and Percona
    // label by the identifier as typed, so 'Host' reads back as 'Host' on all
    // of them. Keep the spelling and the $row['Host'] read below in step.
    $hosts_result = $this->query("SELECT Host FROM mysql.user WHERE User = '%s'", $username);

    if (!$hosts_result) {
      // The host lookup itself failed, so the state is unknown: fail closed.
      // $success was previously returned here before it was ever assigned.
      drush_log(dt("REVOKE/0: Could not read host entries for sql user: @var", array('@var' => $username)), 'notice');
      return FALSE;
    }

    $success = true;

    // Since grant_privileges() escapes _ and % in the ON clause, the stored
    // spelling of a site's own grant is the escaped one (`site\_0`.*); grants
    // issued before that escaping hold the unescaped spelling. MySQL matches a
    // REVOKE against the stored spelling only, so both spellings must be
    // recognised below and each one revoked exactly as stored -- revoking the
    // wrong spelling raises 1141 and a superseded user keeps ALL PRIVILEGES on
    // a freed name a future site can take. Only plain identifiers ever carry
    // the escaped spelling, mirroring the grant side.
    $name_spellings = array($name);
    if (preg_match('/^[A-Za-z0-9_]+$/', $name) === 1) {
      $escaped = str_replace(array('_', '%'), array('\_', '\%'), $name);
      if ($escaped !== $name) {
        $name_spellings[] = $escaped;
      }
    }

    while ($row = $hosts_result->fetch()) {
      $host = $row['Host'];

      // Skip desired hosts; handle them separately if needed
      if (in_array($host, $desired_hosts)) {
        continue;
      }

      // A stray host entry gets the same per-database semantics as the
      // desired hosts below: destroying one site must never touch grants on
      // databases it is not destroying, whatever host row the account holds.
      // Import takes db_user verbatim from the site's settings, so a shared
      // user can sit at `%` on a box without clstr.cnf -- a stray host here
      // -- and the former global REVOKE ALL PRIVILEGES, GRANT OPTION plus
      // unconditional DROP stripped its every grant on every database the
      // moment any one of its sites was destroyed. An entry whose grants
      // were confined to the destroyed database's `db`.* scope still
      // converges to bare USAGE below and is dropped, so genuinely stray
      // rows keep going away; object-level grants are surfaced below.
      $grants_result = $this->query("SHOW GRANTS FOR `%s`@`%s`", $username, $host);
      $stored_spellings = array();
      $grant_found = false;
      $object_grants = array();

      if ($grants_result) {
        while ($grant = $grants_result->fetch()) {
          $grant_statement = array_pop($grant);
          // Check for a grant on this specific database, in whichever spelling
          // MySQL stored. SHOW GRANTS carries the single backslash verbatim
          // over PDO; the doubled form is mysql CLI display escaping only.
          foreach ($name_spellings as $spelling) {
            if (preg_match("/^GRANT .+ ON `" . preg_quote($spelling, '/') . "`\.\*/", $grant_statement)) {
              $stored_spellings[$spelling] = $spelling;
            }
            // Table, column and routine grants live one level below the
            // database and can never match the `db`.* matcher above; collect
            // them verbatim for the per-object revoke below. Unescaped
            // spelling only: the stored name is literal at object scope, so
            // an escaped-spelling row belongs to a different, literally
            // backslash-named database and is left alone here.
            elseif ($spelling === $name && preg_match("/^GRANT .+ ON (PROCEDURE |FUNCTION )?`" . preg_quote($spelling, '/') . "`\./", $grant_statement)) {
              $object_grants[] = $grant_statement;
            }
          }
          // Check for any real grant beyond GRANT USAGE (used for DROP decision).
          if (!preg_match("/^GRANT USAGE ON /", $grant_statement)) {
            $grant_found = true;
          }
        }
      }

      // A table, column or routine level grant on the destroyed database sits
      // below the `db`.* scope the REVOKEs further down target, yet holds
      // access scoped to a freed name a future site can take.
      // grant_privileges() never mints such grants -- the shape is operator
      // or import created -- so each collected row is revoked per object,
      // exactly as stored, and only a row that cannot be provably revoked
      // keeps the account, with the warning still marking the task.
      $object_kept = 0;
      if (!empty($object_grants)) {
        $object_kept = $this->revoke_object_grants($object_grants, $name, $username, $host);
        if ($object_kept) {
          drush_log(dt("REVOKE/1: sql user @var holds table, column or routine level grants on @name that could not be revoked; leaving the account and those grants in place", array('@var' => $username, '@name' => $name)), 'warning');
        }
        else {
          drush_log(dt("REVOKE/1: revoked table, column or routine level grants held by sql user @var on @name", array('@var' => $username, '@name' => $name)), 'notice');
        }
      }

      // Only REVOKE spellings confirmed above, each exactly as stored; the
      // spelling is interpolated, never passed as %s, for the PDO::quote
      // backslash-doubling reason documented on the desired-hosts loop below.
      // An account whose grants on this database were object level only also
      // reaches the drop gates once every collected row is provably gone.
      $revokes_clean = (!empty($stored_spellings) || !empty($object_grants)) && !$object_kept;
      foreach ($stored_spellings as $spelling) {
        $revoke_query = sprintf(
          "REVOKE ALL PRIVILEGES ON `%s`.* FROM `%s`@`%s`",
          $spelling,
          $username,
          $host
        );
        // Doubled percents, as in revoke_object_grants(): query() rescans
        // every statement for %d/%s/%%/%f/%b tokens even when called with no
        // arguments to fill them, so a fully interpolated statement whose
        // identifiers carry such a byte pair reaches the server rewritten.
        // The rescan collapses the doubling back, leaving the executed
        // statement byte-identical to the built one. Nothing BOA mints needs
        // it -- names are [A-Za-z0-9_], and a bare `%` host or a resolved web
        // host both survive the rescan unchanged -- but mysql.user holds
        // whatever rows an operator or an import left, and a wildcard host
        // pattern is exactly the shape that trips it: `%stage.` loses its %s,
        // `%db01.` its %d. An imported db_name or db_user can carry one too;
        // import decodes those rather than copying them.
        $revoke_success = $this->query(str_replace('%', '%%', $revoke_query));
        if (!$revoke_success) {
          drush_log(dt("REVOKE/1: Failed to revoke privileges for sql user: @var", array('@var' => $username)), 'warning');
          $revokes_clean = FALSE;
        }
        $success = $success && $revoke_success;
      }

      // The DROP gates mirror the desired-hosts loop: an unreadable grant
      // list keeps the account -- dropping on unknown state is never safe,
      // and this branch used to drop exactly then, with $grant_found false
      // only because the scan never ran; an account holding no real grants
      // goes -- unless an object row above could not be revoked: a
      // USAGE-prefixed object row never sets $grant_found, and dropping
      // then would contradict the keep just logged; otherwise only a clean
      // revoke pass followed by a re-read showing the bare global USAGE row
      // alone lets it go.
      if (!$grants_result) {
        drush_log(dt("REVOKE/1: Could not read grants for sql user: @var, leaving it as-is", array('@var' => $username)), 'notice');
      }
      elseif (!$grant_found && !$object_kept) {
        // Support for ProxySQL integration
        $this->proxysql_cleanup($name);
        $drop_query = sprintf(
          "DROP USER `%s`@`%s`",
          $username,
          $host
        );
        // Doubled percents for the query() rescan; see REVOKE/1 above.
        $drop_success = $this->query(str_replace('%', '%%', $drop_query));
        if (!$drop_success) {
          drush_log(dt("DROP/1: Failed to drop db user: @var", array('@var' => $username)), 'warning');
        }
        $success = $success && $drop_success;
      }
      elseif ($revokes_clean) {
        // Same bare-USAGE whitelist as DROP/3 below, for the same reasons;
        // like there, it is deliberately stricter than the pre-revoke scan
        // above -- do not unify the two.
        $post_grants = $this->query("SHOW GRANTS FOR `%s`@`%s`", $username, $host);
        if (!$post_grants) {
          drush_log(dt("DROP/4: Could not re-read grants for sql user: @var, keeping it", array('@var' => $username)), 'notice');
        }
        else {
          // Seeded FALSE so a result carrying no rows at all keeps the
          // account too; only rows actually seen can qualify it for the drop.
          $usage_only = FALSE;
          while ($grant = $post_grants->fetch()) {
            $grant_statement = array_pop($grant);
            if (!preg_match("/^GRANT USAGE ON \*\.\* TO /", $grant_statement)
              || strpos($grant_statement, ' WITH GRANT OPTION') !== FALSE) {
              $usage_only = FALSE;
              break;
            }
            $usage_only = TRUE;
          }
          if ($usage_only) {
            // Support for ProxySQL integration
            $this->proxysql_cleanup($name);
            $drop_query = sprintf(
              "DROP USER `%s`@`%s`",
              $username,
              $host
            );
            // Doubled percents for the query() rescan; see REVOKE/1 above.
            $drop_success = $this->query(str_replace('%', '%%', $drop_query));
            if (!$drop_success) {
              drush_log(dt("DROP/4: Failed to drop db user: @var", array('@var' => $username)), 'warning');
            }
            $success = $success && $drop_success;
          }
        }
      }
    }

    // Handle desired hosts separately if necessary
    foreach ($desired_hosts as $desired_host) {
      // Check if user actually exists for this host before attempting REVOKE/DROP.
      // If it doesn't exist (e.g. interrupted previous cleanup), skip silently to
      // avoid spurious warnings that would mark the task as HOSTING_TASK_WARNING.
      $user_exists_result = $this->query(
        "SELECT 1 FROM mysql.user WHERE User = '%s' AND Host = '%s'",
        $username,
        $desired_host
      );
      if (!$user_exists_result || !$user_exists_result->fetch()) {
        drush_log(dt("REVOKE/2: User @var not found for host @host, skipping.", array('@var' => $username, '@host' => $desired_host)), 'notice');
        continue;
      }

      // Use SHOW GRANTS as the single source of truth for both the REVOKE guard
      // and the DROP decision. mysql.db does hold schema-level grant rows on all
      // supported versions (Percona/MySQL 5.7 and 8.x alike), but only that one
      // scope: global grants live in mysql.user, table/column/routine grants in
      // their own tables, and 8.0+ partial revokes in mysql.user restrictions,
      // none of which a mysql.db read can see. A user holding only a global
      // grant has no mysql.db row yet must not be dropped. SHOW GRANTS reports
      // the full effective picture across all scopes in one statement.
      $grants_result = $this->query("SHOW GRANTS FOR `%s`@`%s`", $username, $desired_host);
      $stored_spellings = array();
      $grant_found = false;
      $object_grants = array();

      if ($grants_result) {
        while ($grant = $grants_result->fetch()) {
          $grant_statement = array_pop($grant);
          // Check for a grant on this specific database, in whichever spelling
          // MySQL stored. SHOW GRANTS carries the single backslash verbatim
          // over PDO; the doubled form is mysql CLI display escaping only.
          foreach ($name_spellings as $spelling) {
            if (preg_match("/^GRANT .+ ON `" . preg_quote($spelling, '/') . "`\.\*/", $grant_statement)) {
              $stored_spellings[$spelling] = $spelling;
            }
            // Table, column and routine grants live one level below the
            // database and can never match the `db`.* matcher above; collect
            // them verbatim for the per-object revoke below. Unescaped
            // spelling only: the stored name is literal at object scope, so
            // an escaped-spelling row belongs to a different, literally
            // backslash-named database and is left alone here.
            elseif ($spelling === $name && preg_match("/^GRANT .+ ON (PROCEDURE |FUNCTION )?`" . preg_quote($spelling, '/') . "`\./", $grant_statement)) {
              $object_grants[] = $grant_statement;
            }
          }
          // Check for any real grant beyond GRANT USAGE (used for DROP decision).
          if (!preg_match("/^GRANT USAGE ON /", $grant_statement)) {
            $grant_found = true;
          }
        }
      }

      // Same per-object revoke as the stray-host loop above: every collected
      // row provably revoked, or the account is kept and the warning marks
      // the task.
      $object_kept = 0;
      if (!empty($object_grants)) {
        $object_kept = $this->revoke_object_grants($object_grants, $name, $username, $desired_host);
        if ($object_kept) {
          drush_log(dt("REVOKE/2: sql user @var holds table, column or routine level grants on @name that could not be revoked; leaving the account and those grants in place", array('@var' => $username, '@name' => $name)), 'warning');
        }
        else {
          drush_log(dt("REVOKE/2: revoked table, column or routine level grants held by sql user @var on @name", array('@var' => $username, '@name' => $name)), 'notice');
        }
      }

      // Only REVOKE spellings confirmed above. Skipping silently avoids MySQL
      // 1141 when the user exists globally but holds no grant on this database
      // (e.g. during migrate cleanup). The spelling is interpolated, never
      // passed as %s: query() renders %s through PDO::quote(), which doubles
      // the backslash into a spelling MySQL never stored.
      // An account whose grants on this database were object level only also
      // reaches the drop gates once every collected row is provably gone.
      $revokes_clean = (!empty($stored_spellings) || !empty($object_grants)) && !$object_kept;
      foreach ($stored_spellings as $spelling) {
        $revoke_desired_query = sprintf(
          "REVOKE ALL PRIVILEGES ON `%s`.* FROM `%s`@`%s`",
          $spelling,
          $username,
          $desired_host
        );
        // Doubled percents for the query() rescan; see REVOKE/1 above.
        $revoke_desired = $this->query(str_replace('%', '%%', $revoke_desired_query));
        if (!$revoke_desired) {
          drush_log(dt("REVOKE/2: Failed to revoke privileges for db user: @var", array('@var' => $username)), 'warning');
          $revokes_clean = FALSE;
        }
        $success = $success && $revoke_desired;
      }

      // Drop the user@desired_host if no real grants remain. An unreadable
      // grant list leaves the account as it stands: with the scan above
      // skipped, $grant_found reports nothing about the account's real state,
      // and dropping on unknown state is never safe. An unrevoked object row
      // also keeps the account -- a USAGE-prefixed object row never sets
      // $grant_found, and dropping then would contradict the keep just
      // logged.
      if (!$grants_result) {
        drush_log(dt("REVOKE/2: Could not read grants for sql user: @var, leaving it as-is", array('@var' => $username)), 'notice');
      }
      elseif (!$grant_found && !$object_kept) {
        // Support for ProxySQL integration
        $this->proxysql_cleanup($name);
        $drop_desired_query = sprintf(
          "DROP USER `%s`@`%s`",
          $username,
          $desired_host
        );
        // Doubled percents for the query() rescan; see REVOKE/1 above.
        $drop_desired = $this->query(str_replace('%', '%%', $drop_desired_query));
        if (!$drop_desired) {
          drush_log(dt("DROP/2: Failed to drop db user: @var", array('@var' => $username)), 'warning');
        }
        $success = $success && $drop_desired;
      }
      elseif ($revokes_clean) {
        // A revoke above can leave the account holding nothing: MySQL keeps a
        // privilege-less user as a bare `GRANT USAGE ON *.*` row, so the user
        // a credential rotation (restore, deploy, migrate) supersedes would
        // otherwise linger, one per rotation. Re-read the grants and drop the
        // account only when bare USAGE is all that remains: a db_user imported
        // verbatim from a site's settings may legitimately hold grants on
        // other databases, and any line beyond bare USAGE -- a real privilege,
        // `WITH GRANT OPTION`, or a grant list that cannot be read -- keeps
        // the account. The re-check runs only after every revoke on this host
        // succeeded: dropping on partial or unknown state is never safe, and
        // a kept account holds zero privileges either way. This test is
        // deliberately stricter than the pre-revoke scan above: only the
        // global bare-USAGE row qualifies here, while the scan treats any
        // USAGE-prefixed line as empty -- do not unify the two.
        $post_grants = $this->query("SHOW GRANTS FOR `%s`@`%s`", $username, $desired_host);
        if (!$post_grants) {
          drush_log(dt("DROP/3: Could not re-read grants for sql user: @var, keeping it", array('@var' => $username)), 'notice');
        }
        else {
          // Seeded FALSE so a result carrying no rows at all keeps the
          // account too; only rows actually seen can qualify it for the drop.
          $usage_only = FALSE;
          while ($grant = $post_grants->fetch()) {
            $grant_statement = array_pop($grant);
            if (!preg_match("/^GRANT USAGE ON \*\.\* TO /", $grant_statement)
              || strpos($grant_statement, ' WITH GRANT OPTION') !== FALSE) {
              $usage_only = FALSE;
              break;
            }
            $usage_only = TRUE;
          }
          if ($usage_only) {
            // Support for ProxySQL integration
            $this->proxysql_cleanup($name);
            $drop_desired_query = sprintf(
              "DROP USER `%s`@`%s`",
              $username,
              $desired_host
            );
            // Doubled percents for the query() rescan; see REVOKE/1 above.
            $drop_desired = $this->query(str_replace('%', '%%', $drop_desired_query));
            if (!$drop_desired) {
              drush_log(dt("DROP/3: Failed to drop db user: @var", array('@var' => $username)), 'warning');
            }
            $success = $success && $drop_desired;
          }
        }
      }
    }

    // FLUSH PRIVILEGES is a no-op in MySQL/Percona 8.0+ because DCL statements
    // (GRANT, REVOKE, CREATE USER, DROP USER) automatically update the privilege
    // cache. Retained for MySQL 5.7 compatibility. Not coupled to $success since
    // a flush failure does not indicate a real privilege management problem.
    $this->query("FLUSH PRIVILEGES");

    return $success;
  }

  /**
   * Measure the optimizer statistics of every table a site import loaded.
   *
   * InnoDB gives a new table the statistics of an empty one and measures it
   * later from a background queue that, once nothing new wakes it, takes one
   * table about every ten seconds. A run of Migrate tasks queues thousands of
   * tables that way: a large site went live while its statistics still read
   * as empty, its pages were planned as full table scans, and the database
   * server ran out of CPU long before the queue reached it. ANALYZE TABLE
   * measures them now, a few seconds for a whole site, before the site is
   * switched to the new database. It stays in the binary log, as the import
   * does, so a replica measures the same tables. A table another session
   * holds is waited for 30 seconds at most. A failure only warns: the data
   * is in place either way, and InnoDB still measures it later. PHP 5.6-safe.
   */
  function refresh_table_statistics($db_name) {
    $this->ensure_connected();
    if (!$this->conn || (string) $db_name === '') {
      return FALSE;
    }
    $start = microtime(TRUE);
    $result = $this->query("SELECT TABLE_NAME FROM information_schema.TABLES WHERE TABLE_SCHEMA = '%s' AND TABLE_TYPE = 'BASE TABLE' AND ENGINE = 'InnoDB'", $db_name);
    if (!$result) {
      drush_log(dt('Could not list the tables of @db to measure their statistics.', array('@db' => $db_name)), 'warning');
      return FALSE;
    }
    $tables = array();
    while ($row = $result->fetch()) {
      $tables[] = '`' . str_replace('`', '``', $db_name) . '`.`' . str_replace('`', '``', $row[0]) . '`';
    }
    if (!count($tables)) {
      return TRUE;
    }
    $old_wait = 0;
    $wait = $this->query("SELECT @@SESSION.lock_wait_timeout");
    if ($wait && ($row = $wait->fetch()) && isset($row[0])) {
      $old_wait = (int) $row[0];
    }
    if ($old_wait > 30) {
      $this->query("SET SESSION lock_wait_timeout = %d", 30);
    }
    $failed = array();
    foreach (array_chunk($tables, 100) as $chunk) {
      // Doubled percents for the query() rescan (see REVOKE/1 in revoke()).
      $analyze = $this->query(str_replace('%', '%%', 'ANALYZE TABLE ' . implode(', ', $chunk)));
      if (!$analyze) {
        $failed[] = count($chunk) . ' tables refused';
        continue;
      }
      while ($row = $analyze->fetch()) {
        if (isset($row['Msg_type']) && strtolower($row['Msg_type']) === 'error') {
          $failed[] = $row['Table'] . ': ' . $row['Msg_text'];
        }
      }
    }
    if ($old_wait > 30) {
      $this->query("SET SESSION lock_wait_timeout = %d", $old_wait);
    }
    if (count($failed)) {
      drush_log(dt('Could not measure the optimizer statistics of every table in @db (@failed); InnoDB measures them later on its own.', array('@db' => $db_name, '@failed' => implode('; ', array_slice($failed, 0, 5)))), 'warning');
      return FALSE;
    }
    drush_log(dt('Measured the optimizer statistics of @count tables in @db in @secs s.', array('@count' => count($tables), '@db' => $db_name, '@secs' => round(microtime(TRUE) - $start, 1))), 'info');
    return TRUE;
  }

  function import_dump($dump_file, $creds) {
    if (empty($creds)) {
      $creds = $this->generate_site_credentials();
    }
    extract($creds);

    $enable_myquick = FALSE;
    $myloader_path = FALSE;
    $myquick_creds_log = '/data/conf/_myquick_creds_log.txt';

    $backup_mode = provision_backup_mode_resolve();

    if (empty($backup_mode) && !drush_get_option('is_restore', FALSE)) {
      // Never take the MyQuick fast-import path on a restore: tmp_expim then
      // holds the PRE-restore safety dump of the CURRENT database, and
      // importing it silently restores nothing. The classic path imports the
      // archive's own database.sql instead.
      drush_log(dt("MyQuick import_dump mysql.php db_name first @var", array('@var' => $db_name)), 'info');
      $mydumper_path = '/usr/local/bin/mydumper';
      $myloader_path = '/usr/local/bin/myloader';
      $script_user = d('@server_master')->script_user;
      $aegir_root = d('@server_master')->aegir_root;
      $backup_path = d('@server_master')->backup_path;
      $oct_db_dirx = $backup_path . '/tmp_expim';
      $enable_myquick = $aegir_root . '/static/control/MyQuick.info';
      drush_log(dt("MyQuick import_dump mysql.php enable_myquick @var", array('@var' => $enable_myquick)), 'info');
    }

    if (is_file($enable_myquick) && is_executable($myloader_path)) {

      // The store stays this flow's through the import (provision_expim_lock()).
      if (!provision_expim_lock('import', dt('the import of @db', array('@db' => $db_name)))) {
        return;
      }

      if ($db_name) {
        $mycnf = $this->generate_mycnf();

        // mydumper and myloader connect with the admin credentials of the db
        // server THIS site subscribes to, taken from that server's master_db
        // ($this->creds): the identity every other database operation on this
        // service object already uses. The instance's .oN.pass.php used to be
        // read here instead; it always describes the master box's own server,
        // so a site on an additional db server had its dump taken from, and
        // its import loaded into, the wrong server. User and password are
        // resolved as a pair: a master_db missing either half falls back to
        // the site's own credentials together, never to an admin user with a
        // site password. The port comes from the server property rather than
        // from master_db, which the master password rotation rewrites without
        // a port.
        if (!empty($this->creds['user']) && !empty($this->creds['pass'])) {
          $oct_db_user = $this->creds['user'];
          $oct_db_pass = $this->creds['pass'];
        }
        else {
          $oct_db_user = $db_user;
          $oct_db_pass = $db_passwd;
        }
        $oct_db_host = empty($this->creds['host']) ? $db_host : $this->creds['host'];
        $oct_db_port = empty($this->server->db_port) ? $db_port : $this->server->db_port;

        if ($this->server->db_port == '6033') {
          if (is_readable('/opt/tools/drush/proxysql_adm_pwd.inc')) {
            include('/opt/tools/drush/proxysql_adm_pwd.inc');
            if ($writer_node_ip) {
              drush_log('Skip ProxySQL in import_dump', 'notice');
              $oct_db_host = $writer_node_ip;
              $oct_db_port = '3306';
            }
            else {
              drush_log('Using ProxySQL in import_dump', 'notice');
            }
          }
        }
      }
      else {
        drush_log(dt("MyQuick import_dump mysql.php FAIL no db_name @var", array('@var' => $db_name)), 'info');
      }

      if (!is_dir($oct_db_dirx)) {
        drush_log(dt("MyQuick import_dump mysql.php fail oct_db_dirx @var", array('@var' => $oct_db_dirx)), 'info');
        drush_set_error('PROVISION_DB_IMPORT_FAILED', dt('Database import failed (dir: %dir)', array('%dir' => $oct_db_dirx)));
      }

      $threads = provision_count_cpus();
      $threads = max(2, intval($threads / 4) + 1);
      drush_log(dt("MyQuick import_dump mysql.php db_name second @var", array('@var' => $db_name)), 'info');
      if (provision_file()->exists($myquick_creds_log)->status()) {
        drush_log(dt("MyQuick import_dump mysql.php oct_db_user @var", array('@var' => $oct_db_user)), 'info');
        drush_log(dt("MyQuick import_dump mysql.php oct_db_pass @var", array('@var' => $this->secret_hint($oct_db_pass))), 'info');
        drush_log(dt("MyQuick import_dump mysql.php oct_db_host @var", array('@var' => $oct_db_host)), 'info');
        drush_log(dt("MyQuick import_dump mysql.php oct_db_port @var", array('@var' => $oct_db_port)), 'info');
      }

      // Create pre-db-import flag file.
      $pre_import_flag = $backup_path . '/.pre_import_flag.pid';
      $pre_import_flag_blank = "Starting Import \n";
      $local_description = 'Adding Pre-DB-Import Flag-File import_dump mysql.php';
      if (!provision_file()->exists($pre_import_flag)->status()) {
        provision_file()->file_put_contents($pre_import_flag, $pre_import_flag_blank)
          ->succeed('Generated blank ' . $local_description)
          ->fail('Could not generate ' . $local_description);
      }

      if (is_dir($oct_db_dirx) &&
        $db_name &&
        $oct_db_user &&
        $oct_db_pass &&
        $oct_db_host &&
        $oct_db_port) {
        // The tmp_expim store is shared by every site of the account, and a
        // concurrent export rotates it wholesale; importing whatever sits
        // there has restored the WRONG database into a site before.
        // mydumper names its schema-create file after the source database,
        // so the store itself proves whose dump it holds - even for dumps
        // made by older code. Acceptance rules:
        // - a mixed store (two databases' dumps) or an empty one: refuse;
        // - this database's own dump: import;
        // - a single foreign dump: import ONLY inside the internal flow
        //   that dumped it (clone/migrate import a source-named dump into
        //   the target database, marked by the internal-backup flag, and
        //   the dump carries the flow's mark); any other is a leftover or
        //   another task's dump - the exact shape that imported the wrong
        //   database in the past - so refuse.
        $own_dump = glob($oct_db_dirx . '/' . $db_name . '-schema-create.sql*');
        $all_dumps = glob($oct_db_dirx . '/*-schema-create.sql*');
        $own_count = is_array($own_dump) ? count($own_dump) : 0;
        $all_count = is_array($all_dumps) ? count($all_dumps) : 0;
        $internal_flow = provision_internal_flow_active();
        $import_allowed = FALSE;
        if ($all_count && $own_count == $all_count) {
          $import_allowed = TRUE;
        }
        elseif ($all_count && !$own_count && $internal_flow) {
          $foreign_names = array();
          foreach ($all_dumps as $dump_file) {
            $foreign_names[] = basename($dump_file);
          }
          // A clone/migrate imports its own source dump under the target
          // database name (Aegir renames databases mid-flow, which is why
          // the store cannot be bound to a database name). Verify the store
          // holds exactly ONE database's dump, and that the dump was
          // written AFTER the internal flag: the flag is created before the
          // flow's own backup dumps, so a legitimate flow always leaves
          // metadata newer than the flag, while a dump left behind by an
          // earlier broken task always predates it.
          $distinct = array();
          foreach ($foreign_names as $foreign_name) {
            $distinct[preg_replace('/-schema-create\.sql.*$/', '', $foreign_name)] = TRUE;
          }
          $metadata_file = $oct_db_dirx . '/metadata';
          $dump_fresh = is_file($metadata_file)
            && (@filemtime($metadata_file) >= @filemtime($backup_path . '/.internal_backup_flag.pid'));
          if (count($distinct) == 1 && $dump_fresh && provision_expim_store_is_mine()) {
            $import_allowed = TRUE;
            drush_log(dt('Fast import of the internal-flow source dump @found into database @db.', array('@found' => implode(', ', $foreign_names), '@db' => $db_name)), 'info');
          }
          elseif (count($distinct) == 1 && $dump_fresh) {
            drush_log(dt('The foreign dump @found in the shared store was not made by this task.', array('@found' => implode(', ', $foreign_names))), 'warning');
          }
        }
        if ($import_allowed) {
          $this->store_collation_5x($oct_db_dirx);
          $this->store_sql_mode_8x($oct_db_dirx);
        }
        if (!$import_allowed) {
          $found_dumps = array();
          if (is_array($all_dumps)) {
            foreach ($all_dumps as $dump_file) {
              $found_dumps[] = basename($dump_file);
            }
          }
          drush_set_error('PROVISION_DB_IMPORT_FAILED', dt('Refusing the fast database import: the shared dump store does not provably hold this site\'s database (expected @db, internal flow: @flow, found: @found). A concurrent backup may have rotated the store - re-run the task.', array('@db' => $db_name, '@flow' => $internal_flow ? 'yes' : 'no', '@found' => count($found_dumps) ? implode(', ', $found_dumps) : 'no dump at all')));
        }
        elseif ($this->broker_mode()) {
          // The broker loads the store as the site's own database user,
          // proven first, never with an admin login: the site user, then
          // its password, one line each on stdin.
          if ($this->broker_call('load', array('--', $db_name), $db_user . "\n" . $db_passwd . "\n") === FALSE) {
            drush_set_error('PROVISION_DB_IMPORT_FAILED', dt('Database import failed: %output', array('%output' => $this->broker_failure())));
          }
        }
        else {
          // SECURITY: $db_name derives from alias context; $oct_db_* originate
          // in BOA root control files but may contain shell-special characters.
          // Escape every interpolated value with escapeshellarg().
          // FALSE: the import would lose the dump's stored objects, and the
          // error is set; myloader is not run.
          $definer_option = $this->myloader_definer_option($myloader_path, $db_user, $oct_db_dirx);
          if ($definer_option !== FALSE) {
            $command = $myloader_path
              . ' --database=' . escapeshellarg($db_name)
              . ' --host=' . escapeshellarg($oct_db_host)
              . ' --user=' . escapeshellarg($oct_db_user)
              . ' --password=' . escapeshellarg($oct_db_pass)
              . ' --port=' . escapeshellarg($oct_db_port)
              . ' --directory=' . escapeshellarg($oct_db_dirx)
              . ' --threads=' . escapeshellarg($threads)
              . ' --drop-table=DROP' . $this->myloader_binlog_option($myloader_path)
              . $definer_option . $this->db_tls_tool_option($myloader_path, $oct_db_host)
              . ' --verbose=2';
            if (provision_file()->exists($myquick_creds_log)->status()) {
              drush_log(dt("MyQuick import_dump mysql.php Cmd @var", array('@var' => $this->masked_command($command, $oct_db_pass))), 'info');
            }
            $held_login = $this->hold_site_login($db_user, $oct_db_user);
            $success = provision_shell_exec_secret($command, array($oct_db_pass));
            $this->release_site_login($db_user, $held_login);

            if (!$success) {
              // Never interpolate $command into messages: it carries --password.
              drush_set_error('PROVISION_DB_IMPORT_FAILED', dt('Database import failed: %output', array('%output' => join("\n", drush_shell_exec_output()))));
            }
          }
        }

        // Delete pre-db-import flag file.
        provision_file()->unlink($pre_import_flag)
          ->succeed('Remove Pre-DB-Import Flag-File')
          ->fail('Could not remove Pre-DB-Import Flag-File');

        // Create post-db-import flag file.
        $post_import_flag = $backup_path . '/.post_import_flag.pid';
        $post_import_flag_blank = "Post-DB-Import \n";
        $local_description = 'Adding Post-DB-Import Flag-File import_dump mysql.php';
        if (!provision_file()->exists($post_import_flag)->status()) {
          provision_file()->file_put_contents($post_import_flag, $post_import_flag_blank)
            ->succeed('Generated blank ' . $local_description)
            ->fail('Could not generate ' . $local_description);
        }
      }
    }
    else {
      $load_file = $this->classic_load_file($dump_file);
      if ($load_file === FALSE) {
        drush_set_error('PROVISION_DB_IMPORT_FAILED', dt('Database import failed: the dump carries statement lines the site\'s own login cannot run as written, and no rewritten copy could be written to the backup directory'));
        return;
      }

      $cmd = sprintf("mysql --defaults-file=/dev/fd/3 --force %s", escapeshellcmd($db_name));

      // A deadlock (1213) or a lock wait timeout (1205) ends only the
      // statement MySQL picked, with its transaction, and asks the client to
      // run it again: another session, InnoDB's own background threads among
      // them, held a lock on the new database for a moment. A load whose first
      // error is one of them runs again from the start, at most twice, a few
      // seconds apart; a mysqldump file drops each table, view and stored
      // object before it creates it, so it lands whole over what the last run
      // left. It does not run again while another session of the loading
      // login is on the database, and the events the last run made are
      // dropped first (import_rerun_ready()). A load whose first error is
      // another one, or the last run's errors, are reported below as before.
      $attempt = 1;
      while (TRUE) {
        $success = $this->safe_shell_exec($cmd, $db_host, $db_user, $db_passwd, $load_file);
        if (!$success || $attempt >= 3 || !$this->import_errors_retryable($this->safe_shell_exec_output)) {
          break;
        }
        // The rerun check runs its own queries: the load's output is kept
        // for the error read below when the load does not run again.
        $load_output = $this->safe_shell_exec_output;
        if (!$this->import_rerun_ready($db_name, $db_host, $db_user, $db_passwd)) {
          $this->safe_shell_exec_output = $load_output;
          break;
        }
        drush_log(dt('The first error of the load of database @db is a lock error MySQL asks to retry (@errors): loading the dump again, run @next of 3.', array('@db' => $db_name, '@errors' => $this->import_error_lines($load_output, 3), '@next' => $attempt + 1)), 'notice');
        sleep(2 * $attempt);
        $attempt++;
      }
      if ($load_file !== $dump_file) {
        @unlink($load_file);
      }

      drush_log(sprintf("Importing database using command: %s", $cmd));

      // --force makes the client CONTINUE past every failing statement and
      // still exit 0, so the exit status alone cannot tell a clean restore
      // from one where every CREATE TABLE failed. Measured on Percona 8.4: a
      // dump whose statements all fail imports "successfully" and leaves the
      // database empty; a partially failing dump silently loses whole tables.
      // That matters most on Restore, which ALWAYS takes this branch and
      // whose post-hook drops the ORIGINAL database once no error is set.
      // --force is kept so a salvageable dump still loads as much as it can,
      // but the errors it prints are now read and reported.
      $import_errors = $this->import_error_lines($this->safe_shell_exec_output, 10);
      if (!$success) {
        drush_set_error('PROVISION_DB_IMPORT_FAILED', dt("Database import failed: %output", array('%output' => $this->safe_shell_exec_output)));
      }
      elseif ($import_errors && !drush_get_option('force', FALSE)) {
        drush_set_error('PROVISION_DB_IMPORT_FAILED', dt("Database import reported errors and is INCOMPLETE - refusing to treat it as restored: %errors", array('%errors' => $import_errors)));
      }
    }
  }

  function grant_host(Provision_Context_server $server) {
    $user = 'intntnllyInvalid';
    drush_command_invoke_all_ref('provision_db_username_alter', $user, $this->server->remote_host);

    $command = sprintf('mysql -u %s -h %s -P %s -e "SELECT VERSION()"',
      escapeshellarg($user),
      escapeshellarg($this->server->remote_host),
      escapeshellarg($this->server->db_port));

    $server->shell_exec($command);
    $output = implode('', drush_shell_exec_output());
    if (preg_match("/Access denied for user 'intntnllyInvalid'@'([^']*)'/", $output, $match)) {
      return $match[1];
    }
    elseif (preg_match("/Host '([^']*)' is not allowed to connect to/", $output, $match)) {
      return $match[1];
    }
    elseif (preg_match("/ERROR 2002 \(HY000\): Can't connect to local MySQL server through socket '([^']*)'/", $output, $match)) {
      return drush_set_error('PROVISION_DB_CONNECT_FAIL', dt('Local database server not running, or not accessible via socket (%socket): %msg', array('%socket' => $match[1], '%msg' => join("\n", drush_shell_exec_output()))));
    }
    elseif (preg_match("/ERROR 2003 \(HY000\): Can't connect to MySQL server on/", $output, $match)) {
      return drush_set_error('PROVISION_DB_CONNECT_FAIL', dt('Connection to database server failed: %msg', array('%msg' => join("\n", drush_shell_exec_output()))));
    }
    elseif (preg_match("/ERROR 2005 \(HY000\): Unknown MySQL server host '([^']*)'/", $output, $match)) {
      return drush_set_error('PROVISION_DB_CONNECT_FAIL', dt('Cannot resolve database server hostname (%host): %msg', array('%host' => $match[1], '%msg' => join("\n", drush_shell_exec_output()))));
    }
    else {
      return drush_set_error('PROVISION_DB_CONNECT_FAIL', dt('Dummy connection failed to fail. Either your MySQL permissions are too lax, or the response was not understood. See http://is.gd/Y6i4FO for more information. %msg', array('%msg' => join("\n", drush_shell_exec_output()))));
    }
  }

  /**
   * Generate the contents of a mysql config file containing database
   * credentials.
   */
  function generate_mycnf($db_host = NULL, $db_user = NULL, $db_passwd = NULL, $db_port = NULL) {
    // Look up defaults, if no credentials are provided.
    if (is_null($db_host)) {
      $db_host = drush_get_option('db_host');
    }
    if (is_null($db_user)) {
      $db_user = urldecode(drush_get_option('db_user'));
    }
    drush_command_invoke_all_ref('provision_db_username_alter', $db_user, $db_host);
    if (is_null($db_passwd)) {
      $db_passwd = urldecode(drush_get_option('db_passwd'));
    }
    if (is_null($db_port)) {
      $db_port = $this->server->db_port;
    }

    $mycnf = sprintf('[client]
host=%s
user=%s
password="%s"
port=%s
', $db_host, $db_user, $db_passwd, $db_port);

    if ($this->server->utf8mb4_is_supported) {
      $mycnf .= "default-character-set=utf8mb4" . PHP_EOL;
    }

    // A checked TLS link where BOA armed one for this host
    // (provision_db_tls_ca()): the client refuses a server whose certificate
    // does not check or does not name the host, instead of taking it plain.
    $tls_ca = function_exists('provision_db_tls_ca') ? provision_db_tls_ca($db_host) : FALSE;
    if ($tls_ca !== FALSE) {
      $mycnf .= 'ssl-ca=' . $tls_ca . PHP_EOL . 'ssl-mode=VERIFY_IDENTITY' . PHP_EOL;
    }

    return $mycnf;
  }

  /**
   * Generate the descriptors necessary to open a process with readable and
   * writeable pipes.
   */
  function generate_descriptorspec($stdin_file = NULL) {
    $stdin_spec = is_null($stdin_file) ? array("pipe", "r") : array("file", $stdin_file, "r");
    $descriptorspec = array(
      0 => $stdin_spec,         // stdin is a pipe that the child will read from
      1 => array("pipe", "w"),  // stdout is a pipe that the child will write to
      2 => array("pipe", "w"),  // stderr is a file to write to
      3 => array("pipe", "r"),  // fd3 is our special file descriptor where we pass credentials
    );
    return $descriptorspec;
  }

  /**
   * Return an array of regexes to filter lines of mysqldumps.
   */
  function get_regexes() {
    static $regexes = NULL;
    if (is_null($regexes)) {
      $regexes = array(
        // remove DEFINER entries
        '#/\*!50013 DEFINER=.*/#' => FALSE,
        // remove another kind of DEFINER line
        '#/\*!50017 DEFINER=`[^`]*`@`[^`]*`\s*\*/#' => '',
      ) + $this->get_statement_regexes() + array(
        // remove broken CREATE ALGORITHM entries
        '#/\*!50001 CREATE ALGORITHM=UNDEFINED \*/#' => "/*!50001 CREATE */",
      );

      // Allow regexes to be altered or appended to.
      drush_command_invoke_all_ref('provision_mysql_regex_alter', $regexes);
    }
    return $regexes;
  }

  /**
   * The entries of get_regexes() that match a statement from the start of
   * its line, where no data row starts. A classic load applies them as well
   * (classic_load_file()), since a dump made before an entry was added still
   * carries the line it rewrites.
   */
  function get_statement_regexes() {
    return array(
      // a trigger made under ANSI_QUOTES (Drupal 7 connects in that
      // sql_mode) names its definer in double quotes
      '#^(/\*!50003 CREATE\*/ )/\*!50017 DEFINER="[^"]*"@"[^"]*"\s*\*/#' => '$1',
      // the DEFINER of an event
      '#^(/\*!50106 CREATE\*/ )/\*!50117 DEFINER=(`[^`]*`|"[^"]*")@(`[^`]*`|"[^"]*")\s*\*/#' => '$1',
      // the DEFINER of a stored procedure or function, written bare at the
      // start of its CREATE line, in double quotes under ANSI_QUOTES
      '#^CREATE DEFINER=(`[^`]*`|"[^"]*")@(`[^`]*`|"[^"]*") (PROCEDURE|FUNCTION) #' => 'CREATE $3 ',
      // a routine, event or trigger made while the database had another
      // default collation is wrapped in ALTER DATABASE lines naming the
      // dumped database, which the database user loading the dump into
      // its own database may not alter (ERROR 1044); without the name
      // they apply to the database being loaded
      '#^ALTER DATABASE (`[^`]*`|"[^"]*") (CHARACTER SET [A-Za-z0-9_]+ COLLATE [A-Za-z0-9_]+ ;+)$#' => 'ALTER DATABASE $2',
    );
  }

  /**
   * The rewrites that keep a MySQL 5.x dump's utf8mb4 tables and columns on
   * the collation they had there, for a load on a server of another
   * version.
   *
   * 5.x names a utf8mb4 table's or column's collation only when it is not
   * that character set's default, utf8mb4_general_ci; 8.x's default is
   * utf8mb4_0900_ai_ci, so such a table or column made from a 5.x dump on
   * 8.x took that one. 8.x's own dumps name the collation on every utf8mb4
   * table and column, and these entries are used only for a dump whose
   * header names a 5.x server (classic_load_collation_regexes()). A stored
   * routine's parameters and return type are written without a collation
   * by 5.x and 8.x alike, so the line cannot tell which one it had: they
   * are left as they are.
   */
  function collation_5x_regexes() {
    return array(
      // the table's own line, as SHOW CREATE TABLE writes it on 5.x
      '#^(\) ENGINE=[A-Za-z0-9_]+(?: AUTO_INCREMENT=[0-9]+)? DEFAULT CHARSET=utf8mb4)(?![A-Za-z0-9_]| COLLATE=)#' => '$1 COLLATE=utf8mb4_general_ci',
      // a column whose character set is not its table's
      '#^(  `(?:[^`]|``)+` (?:(?:var)?char\([0-9]+\)|(?:tiny|medium|long)?text|(?:enum|set)\(\'(?:[^\'\\\\]++|\'\'|\\\\.)*+\'(?:,\'(?:[^\'\\\\]++|\'\'|\\\\.)*+\')*+\)) CHARACTER SET utf8mb4)(?![A-Za-z0-9_]| COLLATE )#' => '$1 COLLATE utf8mb4_general_ci',
    );
  }

  /**
   * collation_5x_regexes() for a dump read from $in when its header names a
   * 5.x server and this service's server is not one (or cannot be asked),
   * otherwise none; $here gets that server's version when it was asked.
   * Reads the header only; the caller rewinds. PHP 5.6-safe.
   */
  function classic_load_collation_regexes($in, &$here = NULL) {
    $made_on = '';
    for ($i = 0; $i < 12 && ($piece = fgets($in, 4096)) !== FALSE; $i++) {
      if (preg_match('/^-- Server version\s+([0-9][^\s]*)/', $piece, $m)) {
        $made_on = $m[1];
        break;
      }
      if (trim($piece) !== '' && strpos($piece, '--') !== 0) {
        break;
      }
    }
    if (!preg_match('/^5\./', $made_on)) {
      return array();
    }
    // A refused connect sets no error here: the load itself reports it.
    if (is_null($this->conn)) {
      $this->connect(TRUE);
    }
    $here = $this->conn ? $this->server_version() : FALSE;
    if (is_string($here) && preg_match('/^5\./', $here)) {
      return array();
    }
    return $this->collation_5x_regexes();
  }

  /**
   * The first $max ERROR lines of a load's output, one per line, or ''.
   */
  function import_error_lines($output, $max) {
    if (!preg_match_all('/^ERROR .*/m', $output, $matches)) {
      return '';
    }
    return implode("\n", array_slice($matches[0], 0, $max));
  }

  /**
   * TRUE when the first ERROR line of a load's output is a deadlock (1213) or
   * a lock wait timeout (1205), the two errors MySQL ends with "try
   * restarting transaction". The errors after it can be its own fallout: a
   * table its DROP could not remove is then "already exists" (1050) and gets
   * the dump's rows over its own. A first error of any other kind would only
   * repeat. PHP 5.6-safe.
   */
  function import_errors_retryable($output) {
    if (!preg_match('/^ERROR .*/m', $output, $match)) {
      return FALSE;
    }
    return preg_match('/^ERROR (1213|1205) \(/', $match[0]) === 1;
  }

  /**
   * Before a classic load of database $db_name runs again, as the loading
   * login. FALSE when another session of that login is on the database (a
   * Drush or a web request of the site, whose writes into the half-loaded
   * tables the next run would not see), or when that cannot be read. Then
   * it drops the events the last run made: the dump creates them after the
   * data, and an enabled one would fire while the next run loads the tables
   * again. TRUE once none is left. PHP 5.6-safe.
   */
  function import_rerun_ready($db_name, $db_host, $db_user, $db_passwd) {
    $client = 'mysql --defaults-file=/dev/fd/3 -B -N -e ';
    $db = ' ' . escapeshellarg($db_name);
    $sessions = 'SELECT COUNT(*) FROM information_schema.PROCESSLIST WHERE DB = DATABASE() AND ID <> CONNECTION_ID()';
    if (!$this->safe_shell_exec($client . escapeshellarg($sessions) . $db, $db_host, $db_user, $db_passwd)
      || !preg_match('/^([0-9]+)$/m', $this->safe_shell_exec_output, $match)) {
      drush_log(dt('Could not read which sessions are on database @db, so its load does not run again.', array('@db' => $db_name)), 'warning');
      return FALSE;
    }
    if ($match[1] !== '0') {
      drush_log(dt('@n other session(s) of the loading login are on database @db, so its load does not run again.', array('@n' => $match[1], '@db' => $db_name)), 'warning');
      return FALSE;
    }
    $events = 'SELECT EVENT_NAME FROM information_schema.EVENTS WHERE EVENT_SCHEMA = DATABASE()';
    if (!$this->safe_shell_exec($client . escapeshellarg($events) . $db, $db_host, $db_user, $db_passwd)) {
      drush_log(dt('Could not list the events of database @db, so its load does not run again.', array('@db' => $db_name)), 'warning');
      return FALSE;
    }
    $names = array();
    foreach (explode("\n", $this->safe_shell_exec_output) as $line) {
      if ($line !== '') {
        // -B writes a backslash, a tab and a newline in a value escaped.
        $names[] = strtr($line, array('\\\\' => '\\', '\\t' => "\t", '\\n' => "\n", '\\0' => "\0"));
      }
    }
    foreach ($names as $name) {
      $drop = 'DROP EVENT IF EXISTS `' . str_replace('`', '``', $name) . '`';
      if (!$this->safe_shell_exec($client . escapeshellarg($drop) . $db, $db_host, $db_user, $db_passwd)) {
        drush_log(dt('Could not drop the event @name the last load of database @db made, so its load does not run again.', array('@name' => $name, '@db' => $db_name)), 'warning');
        return FALSE;
      }
    }
    if ($names) {
      drush_log(dt('Dropped @n event(s) the last load of database @db made, before loading it again.', array('@n' => count($names), '@db' => $db_name)), 'notice');
    }
    return TRUE;
  }

  /**
   * The dump file a classic load reads: the file itself, or a copy with
   * get_statement_regexes() applied when a line of it still needs them,
   * with classic_load_collation_regexes() applied for a 5.x dump loaded on
   * another version, and with sql_mode_8x_line() applied on a server known
   * to be MySQL 8.x for a dump whose stored objects were made under a mode
   * naming a word 8.x refuses (a dump of a 5.7 or MariaDB server, whose
   * routines, triggers and events 8.x refused to load).
   *
   * An archive made before the dump filter rewrote those statements keeps
   * ALTER DATABASE lines naming the dumped database around an object made
   * under another collation, and a trigger definer in double quotes; the
   * site's own login may run neither (ERROR 1044, ERROR 1227), so its
   * Restore failed and rolled back. A dump made since needs no copy. An
   * archive made on 5.x and restored after the server's upgrade to 8.x
   * turned every utf8mb4 table and column that kept 5.x's default collation
   * to 8.x's default. Only a piece that starts a line is matched: every data
   * row starts with its INSERT, and a long row is read in pieces. The copy
   * is written to the instance's backup directory, readable by its owner
   * only, and the caller removes it after the load; a copy a killed load
   * left there goes at the next classic load (classic_load_sweep()). The
   * copy is written only when the filesystem keeps the headroom the space
   * check keeps (provision_space_margin()) after it. FALSE when the copy
   * cannot be written and a statement needs it; a copy needed only for the
   * collations or the sql_mode lines loads the dump as it is, with a
   * warning. PHP 5.6-safe.
   */
  function classic_load_file($dump_file) {
    $regexes = $this->get_statement_regexes();
    $dir = rtrim(d('@server_master')->backup_path, '/');
    $this->classic_load_sweep($dir);
    $in = @fopen($dump_file, 'rb');
    if ($in === FALSE) {
      // The load reports the missing or unreadable file as before.
      return $dump_file;
    }
    $here = FALSE;
    $collation = $this->classic_load_collation_regexes($in, $here);
    rewind($in);
    $needs = FALSE;
    $needs_collation = FALSE;
    // A 5.x dump's stored routines took 5.x's default, utf8mb4_general_ci,
    // for their utf8mb4 parameters and return value; no dump names it, so
    // on a server known to be MySQL 8.x the copy opens with that default for
    // its session (MariaDB runs a comment for 8.x too and has no such
    // setting, and 8.4 warns that a later release makes it read-only). A
    // routine whose dump sets its own default just before it (a dump made
    // since generate_dump() writes those lines) needs none: only a routine
    // without one makes the copy open with it.
    $routine_re = '#^CREATE (?:DEFINER=(?:`(?:[^`]|``)*`|"(?:[^"]|"")*"|[^\s@]+)@(?:`(?:[^`]|``)*`|"(?:[^"]|"")*"|\S+) )?(?:FUNCTION|PROCEDURE) #';
    $routines_here = $collation && is_string($here) && preg_match('/^8\./', $here);
    $own_re = '#^SET @BOA_UTF8MB4_SQL = IF\(VERSION\(\) [^\n]*, \'SET @BOA_PREV_UTF8MB4 = #';
    $routines = FALSE;
    $own = FALSE;
    $tables = FALSE;
    $mode_words = FALSE;
    $none = array();
    $start = TRUE;
    while (!($needs && ($tables || !$collation) && ($routines || !$routines_here) && $mode_words) && ($piece = fgets($in, 1048576)) !== FALSE) {
      if ($start) {
        if (!$needs && $this->statement_line($piece, $regexes) !== $piece) {
          $needs = TRUE;
        }
        if (!$mode_words && $this->sql_mode_8x_line($piece, $none) !== $piece) {
          $mode_words = TRUE;
        }
        if ($collation && !$tables && $this->statement_line($piece, $collation) !== $piece) {
          $tables = TRUE;
        }
        if ($routines_here && !$routines) {
          if (preg_match($own_re, $piece)) {
            $own = TRUE;
          }
          elseif (preg_match($routine_re, $piece)) {
            $routines = !$own;
            $own = FALSE;
          }
        }
      }
      $start = substr($piece, -1) === "\n";
    }
    $needs_collation = $tables || $routines;
    // a stored object made under a mode naming a word MySQL 8.x refuses (a
    // dump of a 5.7 or MariaDB server): on a server known to be 8.x the copy
    // leaves those words out of its sql_mode line
    $modes = FALSE;
    if ($mode_words) {
      if (!is_string($here)) {
        $here = $this->server_version_quiet();
      }
      $modes = is_string($here) && preg_match('/^8\./', $here);
    }
    if (!$needs && !$needs_collation && !$modes) {
      fclose($in);
      return $dump_file;
    }
    $need = (float) @filesize($dump_file);
    $free = @disk_free_space($dir);
    if (!is_file('/data/conf/disable_space_preflight.cnf') && function_exists('provision_space_margin') && $free !== FALSE) {
      $margin = provision_space_margin($dir);
      // A copy needed only for the collations is made only with room for it
      // and for the load that follows, which writes the database while the
      // copy is still there, often on the same filesystem (the database is
      // taken as the dump's size); without that room the dump loads as it is.
      $room = $needs ? $need + $margin : 2 * $need + $margin;
      if ($free < $room) {
        fclose($in);
        // the figures in a unit that tells the room from the free space
        // (provision.inc); in gigabytes where only this file is loaded
        $figures = function_exists('provision_space_figures') ? provision_space_figures($room, $margin, $free) : array(
          '@need' => round($room / 1073741824, 1),
          '@margin' => round($margin / 1073741824, 1),
          '@free' => round($free / 1073741824, 1),
          '@unit' => 'GB',
        );
        drush_log(dt('The dump\'s rewritten copy needs about @need @unit free on the filesystem holding @dir (@margin @unit of it headroom@load) but only @free @unit is free: free space first (/data/conf/disable_space_preflight.cnf turns this check off)', array(
          '@dir' => $dir,
          '@load' => $needs ? '' : dt(', and as much as the dump again for the load that follows'),
        ) + $figures), 'warning');
        return $needs ? FALSE : $this->classic_load_copy_skipped($dump_file, $tables, $routines, $modes);
      }
    }
    $copy = $dir . '/.classic-load-' . getmypid() . '.sql';
    @unlink($copy);
    $out = @fopen($copy, 'xb');
    if ($out === FALSE) {
      fclose($in);
      return $needs ? FALSE : $this->classic_load_copy_skipped($dump_file, $tables, $routines, $modes);
    }
    @chmod($copy, 0600);
    rewind($in);
    $ok = TRUE;
    $start = TRUE;
    $rewritten = 0;
    $recollated = 0;
    $routines_kept = 0;
    $moded = 0;
    $words = array();
    if ($routines) {
      // the server was read as 8.x; a comment only 8.x runs all the same
      $head = "/*!80000 SET SESSION default_collation_for_utf8mb4 = 'utf8mb4_general_ci' */;\n";
      $ok = fwrite($out, $head) === strlen($head);
    }
    while ($ok && ($piece = fgets($in, 1048576)) !== FALSE) {
      $line = $piece;
      if ($start) {
        $line = $this->statement_line($piece, $regexes);
        if ($line !== $piece) {
          $rewritten++;
        }
        if ($collation) {
          $kept = $this->statement_line($line, $collation);
          if ($kept !== $line) {
            $recollated++;
            $line = $kept;
          }
          if ($routines && preg_match($routine_re, $line)) {
            $routines_kept++;
          }
        }
        if ($modes) {
          $kept = $this->sql_mode_8x_line($line, $words);
          if ($kept !== $line) {
            $moded++;
            $line = $kept;
          }
        }
      }
      $start = substr($piece, -1) === "\n";
      $written = fwrite($out, $line);
      if ($written === FALSE || $written < strlen($line)) {
        $ok = FALSE;
        break;
      }
    }
    fclose($in);
    if (!fclose($out) || !$ok) {
      @unlink($copy);
      return $needs ? FALSE : $this->classic_load_copy_skipped($dump_file, $tables, $routines, $modes);
    }
    if ($rewritten == 1) {
      drush_log(dt('The dump carries 1 statement line written before the dump filter rewrote it (ALTER DATABASE naming the dumped database, a definer in double quotes): it loads from a copy with it rewritten.'), 'notice');
    }
    elseif ($rewritten > 1) {
      drush_log(dt('The dump carries @n statement lines written before the dump filter rewrote them (ALTER DATABASE naming the dumped database, a definer in double quotes): it loads from a copy with them rewritten.', array('@n' => $rewritten)), 'notice');
    }
    if ($recollated) {
      drush_log(dt('The dump was made on MySQL 5.x: @n utf8mb4 table and column definitions that name no collation load from a copy naming the one they had there, utf8mb4_general_ci, not this server\'s default.', array('@n' => $recollated)), 'notice');
    }
    if ($routines_kept == 1) {
      drush_log(dt('The dump was made on MySQL 5.x: its stored routine loads with utf8mb4_general_ci, the default it was made with there, for its utf8mb4 parameters and return value.'), 'notice');
    }
    elseif ($routines_kept > 1) {
      drush_log(dt('The dump was made on MySQL 5.x: its @n stored routines load with utf8mb4_general_ci, the default they were made with there, for their utf8mb4 parameters and return values.', array('@n' => $routines_kept)), 'notice');
    }
    if ($moded) {
      drush_log(dt('The dump\'s stored routines, triggers or events were made under an sql_mode naming words MySQL 8.x refuses (@words): @n of their sql_mode lines load from a copy without them.', array('@words' => implode(', ', array_keys($words)), '@n' => $moded)), 'notice');
    }
    return $copy;
  }

  /**
   * $dump_file, after a warning for each kind of line the copy
   * classic_load_file() could not write would have changed. PHP 5.6-safe.
   */
  function classic_load_copy_skipped($dump_file, $tables, $routines, $modes) {
    if ($tables || $routines) {
      $this->classic_load_collation_skipped($dump_file, $tables, $routines);
    }
    if ($modes) {
      drush_log(dt('The dump\'s stored routines, triggers or events were made under an sql_mode naming words MySQL 8.x refuses, and the dump loads as it is: they fail to load.'), 'warning');
    }
    return $dump_file;
  }

  /**
   * $dump_file, after a warning that the copy keeping a 5.x dump's
   * collations could not be written. PHP 5.6-safe.
   */
  function classic_load_collation_skipped($dump_file, $tables = TRUE, $routines = FALSE) {
    if ($tables && $routines) {
      $what = dt('its utf8mb4 tables and columns that name no collation and its stored routines\' utf8mb4 parameters and return values take');
    }
    elseif ($routines) {
      $what = dt('its stored routines\' utf8mb4 parameters and return values take');
    }
    else {
      $what = dt('its utf8mb4 tables and columns that name no collation take');
    }
    drush_log(dt('The dump was made on MySQL 5.x and loads as it is: @what this server\'s default instead of utf8mb4_general_ci, the one they had there.', array('@what' => $what)), 'warning');
    return $dump_file;
  }

  /**
   * What classic_dump_routine_lines() needs through one classic dump of
   * $db_name: each routine's own utf8mb4 default, as
   * mydumper_object_modes_read() gives it (on any server).
   * PHP 5.6-safe.
   */
  function classic_dump_routine_state($db_name) {
    $colls = array();
    $read = $this->mydumper_object_modes_read($db_name);
    if (is_array($read)) {
      foreach ($read as $key => $value) {
        $parts = explode("\t", $value, 2);
        if (isset($parts[1])) {
          $colls[$key] = $parts[1];
        }
      }
    }
    return array('colls' => $colls, 'start' => TRUE, 'pending' => NULL, 'restore' => FALSE);
  }

  /**
   * $piece of a classic dump, with each routine's own utf8mb4 default around
   * its CREATE when $state knows one.
   *
   * A routine's utf8mb4 parameters and return value take the loading
   * session's default_collation_for_utf8mb4, which no dump names, so a
   * Restore gave them the server's default. mysqldump writes each routine
   * after its DROP line, between a sql_mode line and the line putting the
   * saved sql_mode back: the default goes after the first and the session's
   * own value back after the second, each a statement prepared from one
   * naming MySQL 8 (a 5.x or MariaDB server has no such setting, and 8.4
   * warns that a later release makes it read-only: those run DO 0 in its
   * place). $state['start'] says whether $piece starts a line; the caller
   * keeps it. PHP 5.6-safe.
   */
  function classic_dump_routine_lines($piece, &$state) {
    if (empty($state['start']) || empty($state['colls']) || substr($piece, -1) !== "\n") {
      return $piece;
    }
    $line = substr($piece, 0, -1);
    if (preg_match('#^/\*!50003 DROP (FUNCTION|PROCEDURE) IF EXISTS `((?:[^`]|``)+)` \*/;$#', $line, $m)) {
      $key = $m[1] . ' ' . bin2hex(str_replace('``', '`', $m[2]));
      $state['pending'] = isset($state['colls'][$key]) ? $state['colls'][$key] : NULL;
      return $piece;
    }
    if ($state['pending'] !== NULL && preg_match('#^/\*!50003 SET sql_mode +=[ ]+\'[A-Z0-9_,]*\' \*/ ;$#', $line)) {
      $coll = $state['pending'];
      $state['pending'] = NULL;
      $state['restore'] = TRUE;
      return $piece . "SET @BOA_UTF8MB4_SQL = IF(VERSION() LIKE '8.%', 'SET @BOA_PREV_UTF8MB4 = @@SESSION.default_collation_for_utf8mb4,"
        . " SESSION default_collation_for_utf8mb4 = ''" . $coll . "''', 'DO 0');\n"
        . "PREPARE boa_utf8mb4 FROM @BOA_UTF8MB4_SQL;\n"
        . "EXECUTE boa_utf8mb4;\n";
    }
    if ($state['restore'] && preg_match('#^/\*!50003 SET sql_mode +=[ ]+@saved_sql_mode \*/ ;$#', $line)) {
      $state['restore'] = FALSE;
      return $piece . "SET @BOA_UTF8MB4_SQL = IF(VERSION() LIKE '8.%', 'SET SESSION default_collation_for_utf8mb4 = @BOA_PREV_UTF8MB4', 'DO 0');\n"
        . "PREPARE boa_utf8mb4 FROM @BOA_UTF8MB4_SQL;\n"
        . "EXECUTE boa_utf8mb4;\n"
        . "DEALLOCATE PREPARE boa_utf8mb4;\n";
    }
    return $piece;
  }

  /**
   * Keeps a MySQL 5.x server's utf8mb4 collations in a MyQuick store, the
   * mydumper directory $dir that a deploy (import_site_database()) or
   * import_dump() loads with myloader or the database broker, when this
   * service's server is not 5.x.
   *
   * A site moved from a database server on 5.x to one on 8.x is dumped on
   * the first and loaded on the second; its utf8mb4 tables and columns that
   * kept 5.x's default collation name none in the dump and took 8.x's
   * default. mydumper writes no server version, but 8.x names the collation
   * on every utf8mb4 table and on every column given a character set, so a
   * line naming none was dumped on 5.x. Each table file (*-schema.sql) gets
   * collation_5x_regexes() through a new file in the same directory renamed
   * over it, its mode kept; a file that cannot be rewritten loads as it is,
   * with a warning. Routines, triggers and views are in other files and
   * stay as they are. PHP 5.6-safe.
   */
  function store_collation_5x($dir) {
    $files = @glob($dir . '/*-schema.sql');
    if (!is_array($files) || !$files) {
      return;
    }
    // A refused connect sets no error here: the load itself reports it. A
    // session opened only to read the version goes again at once: it would
    // sit idle through the load, which can outlast the server's wait_timeout,
    // and the statement after the load would meet it closed.
    $opened = is_null($this->conn);
    if ($opened) {
      $this->connect(TRUE);
    }
    $here = $this->conn ? $this->server_version() : FALSE;
    if ($opened && $this->conn && method_exists($this, 'close')) {
      $this->close();
    }
    if (is_string($here) && preg_match('/^5\./', $here)) {
      return;
    }
    $regexes = $this->collation_5x_regexes();
    $recollated = 0;
    $failed = 0;
    foreach ($files as $file) {
      if (is_link($file) || !is_file($file)) {
        continue;
      }
      $lines = @file($file);
      if ($lines === FALSE) {
        $failed++;
        continue;
      }
      $changed = 0;
      foreach ($lines as $i => $line) {
        $kept = $this->statement_line($line, $regexes);
        if ($kept !== $line) {
          $lines[$i] = $kept;
          $changed++;
        }
      }
      if (!$changed) {
        continue;
      }
      $mode = @fileperms($file);
      $new = $file . '.collation';
      @unlink($new);
      $out = @fopen($new, 'xb');
      $text = implode('', $lines);
      $ok = $out !== FALSE && fwrite($out, $text) === strlen($text);
      if ($out !== FALSE && !fclose($out)) {
        $ok = FALSE;
      }
      if ($ok && $mode !== FALSE) {
        $ok = @chmod($new, $mode & 0777);
      }
      if (!$ok || !@rename($new, $file)) {
        @unlink($new);
        $failed++;
        continue;
      }
      $recollated += $changed;
    }
    if ($recollated) {
      drush_log(dt('The database was dumped on MySQL 5.x: @n utf8mb4 table and column definitions that name no collation load naming the one they had there, utf8mb4_general_ci, not this server\'s default.', array('@n' => $recollated)), 'notice');
    }
    // Its stored routines took 5.x's default for their utf8mb4 parameters
    // and return value, and no dump names it: their file sets that default
    // for the load's session just before its first routine (unless the file
    // already sets each routine's own, as one dumped since the object pass
    // writes those lines does), once, when this
    // server is known to be MySQL 8.x (myloader stops on a versioned-comment
    // SET, so it is plain, and reads the file's first lines as mydumper's
    // header: myloader 1.0.19 crashed on a line put above them; MariaDB has
    // no such setting, and 8.4 warns that a later release makes it
    // read-only).
    if ($recollated && is_string($here) && preg_match('/^8\./', $here)) {
      $head = "SET SESSION default_collation_for_utf8mb4 = 'utf8mb4_general_ci';\n";
      $posts = @glob($dir . '/*-schema-post.sql');
      foreach (is_array($posts) ? $posts : array() as $file) {
        if (is_link($file) || !is_file($file)) {
          continue;
        }
        $text = @file_get_contents($file);
        if ($text === FALSE || strpos($text, "\n" . $head) !== FALSE
          || preg_match('#^SET @BOA_UTF8MB4_SQL = #m', $text)
          || !preg_match('/^DROP (?:FUNCTION|PROCEDURE) IF EXISTS `/m', $text, $first, PREG_OFFSET_CAPTURE)) {
          continue;
        }
        $mode = @fileperms($file);
        $new = $file . '.collation';
        @unlink($new);
        $out = @fopen($new, 'xb');
        $text = substr($text, 0, $first[0][1]) . $head . substr($text, $first[0][1]);
        $ok = $out !== FALSE && fwrite($out, $text) === strlen($text);
        if ($out !== FALSE && !fclose($out)) {
          $ok = FALSE;
        }
        if ($ok && $mode !== FALSE) {
          $ok = @chmod($new, $mode & 0777);
        }
        if (!$ok || !@rename($new, $file)) {
          @unlink($new);
          drush_log(dt('The database was dumped on MySQL 5.x and its stored routines\' file could not be rewritten: they take this server\'s default for their utf8mb4 parameters and return value instead of utf8mb4_general_ci.'), 'warning');
          continue;
        }
        drush_log(dt('The database was dumped on MySQL 5.x: its stored routines load with utf8mb4_general_ci, the default they were made with there, for their utf8mb4 parameters and return value.'), 'notice');
      }
    }
    if ($failed) {
      drush_log(dt('The database was dumped on MySQL 5.x and @n of its table files could not be rewritten: their utf8mb4 tables and columns that name no collation take this server\'s default instead of utf8mb4_general_ci, the one they had there.', array('@n' => $failed)), 'warning');
    }
  }

  /**
   * The version this service's server reports, or FALSE, read for a load
   * about to run.
   *
   * A refused connect sets no error here: the load itself reports it. A
   * session opened only to read the version goes again at once: it would sit
   * idle through the load, which can outlast the server's wait_timeout, and
   * the statement after the load would meet it closed. PHP 5.6-safe.
   */
  function server_version_quiet() {
    $opened = is_null($this->conn);
    if ($opened) {
      $this->connect(TRUE);
    }
    $here = $this->conn ? $this->server_version() : FALSE;
    if ($opened && $this->conn && method_exists($this, 'close')) {
      $this->close();
    }
    return $here;
  }

  /**
   * The sql_mode value $mode without the words MySQL 8.x refuses, each word
   * left out set as a key of $removed; $mode itself when it names none.
   *
   * The list is one text with mydumper_object_modes_read()'s. PHP 5.6-safe.
   */
  function sql_mode_8x_words($mode, &$removed) {
    $gone = '/^(?:NO_AUTO_CREATE_USER|NO_FIELD_OPTIONS|NO_KEY_OPTIONS|NO_TABLE_OPTIONS|DB2|MAXDB|MSSQL|MYSQL323|MYSQL40|ORACLE|POSTGRESQL)$/';
    if (!is_array($removed)) {
      $removed = array();
    }
    $keep = array();
    $left = FALSE;
    foreach (explode(',', $mode) as $word) {
      if ($word !== '' && preg_match($gone, $word)) {
        $removed[$word] = TRUE;
        $left = TRUE;
      }
      else {
        $keep[] = $word;
      }
    }
    return $left ? implode(',', $keep) : $mode;
  }

  /**
   * A line of a classic dump: the sql_mode line mysqldump writes before a
   * stored routine, a trigger or an event, without the words MySQL 8.x
   * refuses (sql_mode_8x_words()), the rest of the line as it was; any other
   * line as it is. PHP 5.6-safe.
   */
  function sql_mode_8x_line($line, &$removed) {
    if (strncmp($line, '/*!50003 SET sql_mode ', 22) !== 0
      || !preg_match("#^(/\\*!50003 SET sql_mode +=[ ]+')([A-Z0-9_,]*)(' \\*/ ;;?)$#", $line, $m)) {
      return $line;
    }
    $kept = $this->sql_mode_8x_words($m[2], $removed);
    return $kept === $m[2] ? $line : $m[1] . $kept . substr($line, strlen($m[1]) + strlen($m[2]));
  }

  /**
   * Leaves the sql_mode words MySQL 8.x refuses out of a MyQuick store, the
   * mydumper directory $dir that a deploy (import_site_database()) or
   * import_dump() loads with myloader or the database broker, when this
   * service's server is 8.x.
   *
   * mydumper writes the dumping session's sql_mode into its metadata (the
   * mode myloader sets on its sessions) and into a header line near the top
   * of every file, and the object pass sets it again after each stored
   * object (mydumper_object_modes()). A database dumped from a MySQL 5.7 or
   * MariaDB server whose mode names NO_AUTO_CREATE_USER, a word 8.x no
   * longer has, failed its load on 8.x (ERROR 1231). Those words go
   * (sql_mode_8x_words()) from the SQL_MODE line of the metadata's
   * [myloader_session_variables], from a file's header in its first ten
   * lines (the form the object pass reads) and from the object pass's plain
   * SET SQL_MODE lines, each line's form kept. A 5.7 or MariaDB server, or
   * one whose version cannot be read, takes the store as it is, and so does
   * a store that names no such word, without the server being asked. A data
   * file can be large: its header is changed in place at its length, the
   * value shortened and the line padded with spaces inside its comment, so
   * no byte after it moves. The other files are written through a new file
   * in the same directory renamed over them, their mode kept. A link, or a
   * file that cannot be read or rewritten, loads as it is, with a warning.
   * PHP 5.6-safe.
   */
  function store_sql_mode_8x($dir) {
    $files = @glob($dir . '/*.sql');
    $files = is_array($files) ? $files : array();
    if (file_exists($dir . '/metadata') || is_link($dir . '/metadata')) {
      $files[] = $dir . '/metadata';
    }
    $todo = array();
    $bad = 0;
    $words = array();
    foreach ($files as $file) {
      if (is_link($file)) {
        $bad++;
        continue;
      }
      if (!is_file($file)) {
        continue;
      }
      $found = $this->store_sql_mode_8x_file($file, FALSE, $words);
      if ($found < 0) {
        $bad++;
      }
      elseif ($found > 0) {
        $todo[] = $file;
      }
    }
    if (!$todo && !$bad) {
      return;
    }
    $here = $this->server_version_quiet();
    if (!is_string($here) || !preg_match('/^8\./', $here)) {
      return;
    }
    $changed = 0;
    foreach ($todo as $file) {
      $done = $this->store_sql_mode_8x_file($file, TRUE, $words);
      if ($done > 0) {
        $changed++;
      }
      elseif ($done < 0) {
        $bad++;
      }
    }
    if ($changed) {
      drush_log(dt('The database was dumped under an sql_mode naming words MySQL 8.x refuses (@words): @n file(s) of its store load without them.', array('@words' => implode(', ', array_keys($words)), '@n' => $changed)), 'notice');
    }
    if ($bad) {
      drush_log(dt('@n file(s) of the database\'s store are left as they are (a link, or a file that could not be read or rewritten): an sql_mode word MySQL 8.x refuses in them stops their load.', array('@n' => $bad)), 'warning');
    }
  }

  /**
   * store_sql_mode_8x() on one file of the store: 1 when it names a word
   * MySQL 8.x refuses (and, with $write, is written without it), 0 when it
   * names none, -1 when it cannot be read or written. Each word found is set
   * as a key of $words. PHP 5.6-safe.
   */
  function store_sql_mode_8x_file($file, $write, &$words) {
    $name = basename($file);
    if ($name !== 'metadata' && !preg_match('/-schema(?:-[a-z]+)?\.sql$/', $name)) {
      return $this->store_sql_mode_8x_head($file, $write, $words);
    }
    $lines = @file($file);
    if ($lines === FALSE) {
      return -1;
    }
    $header = "#^(/\\*!40101 SET SQL_MODE=')([A-Z0-9_,]*)('\\*/;)$#";
    // the object pass's own lines, in the files it rewrites
    $plain = preg_match('/-schema-(?:post|triggers)\.sql$/', $name) ? "#^(SET SQL_MODE=')([A-Z0-9_,]*)(';)$#" : FALSE;
    $meta = $name === 'metadata';
    $section = FALSE;
    $head = $meta;
    $changed = FALSE;
    foreach ($lines as $i => $line) {
      if ($meta) {
        if (preg_match('/^\[.*\]\s*$/', $line)) {
          $section = rtrim($line) === '[myloader_session_variables]';
          continue;
        }
        $re = $section ? "#^(SQL_MODE *= *')([A-Z0-9_,]*)'#" : FALSE;
      }
      elseif (!$head && $i < 10 && preg_match($header, $line)) {
        $re = $header;
        $head = TRUE;
      }
      else {
        $re = $plain;
      }
      if ($re === FALSE || !preg_match($re, $line, $m)) {
        continue;
      }
      $kept = $this->sql_mode_8x_words($m[2], $words);
      if ($kept !== $m[2]) {
        $lines[$i] = $m[1] . $kept . substr($line, strlen($m[1]) + strlen($m[2]));
        $changed = TRUE;
      }
    }
    if (!$changed || !$write) {
      return $changed ? 1 : 0;
    }
    $mode = @fileperms($file);
    $new = $file . '.sqlmode';
    @unlink($new);
    $out = @fopen($new, 'xb');
    $text = implode('', $lines);
    $ok = $out !== FALSE && fwrite($out, $text) === strlen($text);
    if ($out !== FALSE && !fclose($out)) {
      $ok = FALSE;
    }
    if ($ok && $mode !== FALSE) {
      $ok = @chmod($new, $mode & 0777);
    }
    if (!$ok || !@rename($new, $file)) {
      @unlink($new);
      return -1;
    }
    return 1;
  }

  /**
   * store_sql_mode_8x_file() on a data file: its header, the first of its
   * first ten lines in the form the object pass reads, changed in place at
   * its length when it names a word MySQL 8.x refuses: the value without
   * those words, the line padded with spaces inside its comment, so it still
   * ends with the comment's close and its semicolon and no byte after it
   * moves. Returns as that does. PHP 5.6-safe.
   */
  function store_sql_mode_8x_head($file, $write, &$words) {
    $h = @fopen($file, $write ? 'r+b' : 'rb');
    if ($h === FALSE) {
      return -1;
    }
    // the name still the file opened, never a link put there since
    clearstatcache();
    $st = @fstat($h);
    $ln = @lstat($file);
    if (!$st || !$ln || is_link($file) || $st['ino'] != $ln['ino'] || $st['dev'] != $ln['dev']) {
      fclose($h);
      return -1;
    }
    $at = 0;
    $n = 0;
    $start = TRUE;
    $m = NULL;
    // read in pieces: a long data row is never held whole
    while ($n < 10 && ($piece = fgets($h, 8192)) !== FALSE) {
      $ends = substr($piece, -1) === "\n";
      if ($start && $ends && preg_match("#^(/\\*!40101 SET SQL_MODE=')([A-Z0-9_,]*)('\\*/;)$#", $piece, $m)) {
        break;
      }
      $m = NULL;
      $at += strlen($piece);
      if ($ends) {
        $n++;
      }
      $start = $ends;
    }
    $kept = $m ? $this->sql_mode_8x_words($m[2], $words) : NULL;
    if (!$m || $kept === $m[2] || !$write) {
      fclose($h);
      return ($m && $kept !== $m[2]) ? 1 : 0;
    }
    $line = $m[1] . $kept . "'" . str_repeat(' ', strlen($m[2]) - strlen($kept)) . "*/;\n";
    if (strlen($line) !== strlen($piece) || fseek($h, $at) !== 0 || fwrite($h, $line) !== strlen($line) || !fflush($h)) {
      // the header put back where a write was cut short
      if (fseek($h, $at) === 0) {
        fwrite($h, $piece);
      }
      fclose($h);
      return -1;
    }
    return fclose($h) ? 1 : -1;
  }

  /**
   * Removes from $dir the copies classic_load_file() made for a load whose
   * process is gone: one killed during the load, or by a reboot, leaves its
   * copy, a dot name no backup purge reaches. A copy whose process number
   * runs again stays until a later load finds it gone. PHP 5.6-safe.
   */
  function classic_load_sweep($dir) {
    $left = @glob($dir . '/.classic-load-*.sql');
    if (!is_array($left)) {
      return;
    }
    foreach ($left as $old) {
      if (preg_match('#/\.classic-load-([0-9]+)\.sql$#', $old, $m) && $m[1] != getmypid() && !file_exists('/proc/' . $m[1])) {
        @unlink($old);
      }
    }
  }

  /**
   * One line with the given statement regexes applied; a regex that fails
   * leaves the line as it was.
   */
  function statement_line($line, $regexes) {
    foreach ($regexes as $find => $replace) {
      $new = preg_replace($find, $replace, $line);
      if (is_string($new)) {
        $line = $new;
      }
    }
    return $line;
  }

  function filter_line(&$line) {
    $regexes = $this->get_regexes();
    foreach ($regexes as $find => $replace) {
      if ($replace === FALSE) {
        if (preg_match($find, $line)) {
          // Remove this line entirely.
          $line = FALSE;
        }
      }
      else {
        $line = preg_replace($find, $replace, $line);
        if (is_null($line)) {
          // preg exploded in our face, oops.
          drush_set_error('PROVISION_BACKUP_FAILED', dt(
            "Error while running regular expression:\n Pattern: !find\n Replacement: !replace",
            array(
              '!find' => $find,
              '!replace' => $replace,
          )));
        }
      }
    }
  }

  /**
   * The options that put stored routines and events into a classic dump.
   *
   * mysqldump writes neither unless asked (triggers it writes by default),
   * so a site that kept them (a function its queries call, a scheduled
   * event) lost them on every Clone, on a Migrate and a Restore without
   * MyQuick, and in a Backup's database.sql. Their definers are stripped by
   * get_regexes(), as those of views and triggers always were, so the
   * database user that loads the dump owns them.
   *
   * The dump runs as the site's own database user, and mysqldump stops the
   * whole dump on a routine whose body that user may not read (one another
   * user defines) and on events it may not list. So each option is asked
   * first, as that user and with the same credentials, and left out with a
   * warning when refused or when the question fails: the dump then runs as
   * it did before. PHP 5.6-safe.
   */
  function mysqldump_objects_option($db_name) {
    $options = '';
    $client = 'mysql --defaults-file=/dev/fd/3 -B -N -e ';
    $routines = "SELECT COUNT(*) FROM information_schema.ROUTINES WHERE ROUTINE_SCHEMA = DATABASE() AND ROUTINE_DEFINITION IS NULL";
    if ($this->safe_shell_exec($client . escapeshellarg($routines) . ' ' . escapeshellarg($db_name), NULL, NULL, NULL)
      && preg_match('/^([0-9]+)$/m', $this->safe_shell_exec_output, $match)
      && $match[1] === '0') {
      $options .= ' --routines';
    }
    else {
      drush_log(dt('The stored routines of @db are left out of its dump: its database user cannot read every one of them (one another user defines) or could not be asked, and mysqldump would stop there.', array('@db' => $db_name)), 'warning');
    }
    if ($this->safe_shell_exec($client . escapeshellarg('SHOW EVENTS') . ' ' . escapeshellarg($db_name), NULL, NULL, NULL)) {
      $options .= ' --events';
    }
    else {
      drush_log(dt('The events of @db are left out of its dump: its database user may not list them or could not be asked, and mysqldump would stop there.', array('@db' => $db_name)), 'warning');
    }
    return $options;
  }

  /**
   * Generate a mysqldump for use in backups.
   *
   * A named $source_db is dumped instead of the site's own database, by the
   * fast path only (the dump-less restore in import_site_database()): the
   * classic branch dumps the site's database with the site's credentials.
   */
  function generate_dump($source_db = NULL) {
    // Set the umask to 077 so that the dump itself is non-readable by the
    // webserver.
    umask(0077);

    // Determine whether to suppress GTID restore information in the dump.
    // MySQL/Percona 8.0+ commonly runs with GTIDs enabled; importing a dump
    // that contains GTID information will fail unless --set-gtid-purged=OFF
    // is passed. Auto-detect from the server rather than relying on a manual
    // drush option, while still allowing explicit override via that option.
    if (drush_get_option('provision_mysqldump_suppress_gtid_restore', FALSE)) {
      // Explicit override set: always suppress GTID restore information.
      $gtid_option = '--set-gtid-purged=OFF';
    }
    else {
      // Auto-detect: query the server's gtid_mode and suppress if GTIDs are on.
      $gtid_option = '';
      $gtid_result = $this->query("SHOW VARIABLES LIKE 'gtid_mode'");
      if ($gtid_result) {
        $gtid_row = $gtid_result->fetch();
        if ($gtid_row && isset($gtid_row['Value']) && strtoupper($gtid_row['Value']) !== 'OFF') {
          $gtid_option = '--set-gtid-purged=OFF';
          drush_log(dt('GTID mode is @mode: adding --set-gtid-purged=OFF to mysqldump.', array('@mode' => $gtid_row['Value'])), 'info');
        }
      }
    }

    if (empty($creds)) {
      $creds = $this->fetch_site_credentials();
    }
    extract($creds);
    if (!empty($source_db)) {
      $db_name = $source_db;
    }

    $enable_myquick = FALSE;
    $mydumper_path = FALSE;
    $myquick_creds_log = '/data/conf/_myquick_creds_log.txt';

    $backup_mode = provision_backup_mode_resolve();

    if (empty($backup_mode)) {
      drush_log(dt("MyQuick generate_dump mysql.php db_name @var", array('@var' => $db_name)), 'info');
      $mydumper_path = '/usr/local/bin/mydumper';
      $myloader_path = '/usr/local/bin/myloader';
      $script_user = d('@server_master')->script_user;
      $aegir_root = d('@server_master')->aegir_root;
      $backup_path = d('@server_master')->backup_path;
      $oct_db_dirx = $backup_path . '/tmp_expim';
      $enable_myquick = $aegir_root . '/static/control/MyQuick.info';
      drush_log(dt("MyQuick generate_dump mysql.php enable_myquick @var", array('@var' => $enable_myquick)), 'info');
    }

    if (is_file($enable_myquick) && is_executable($mydumper_path)) {

      // The store is the account's, one flow's at a time: from here to the
      // import or the rotation of this dump (provision_expim_lock()).
      if (!provision_expim_lock('dump', dt('the dump of @db', array('@db' => $db_name)))) {
        return;
      }

      $oct_db_test = $oct_db_dirx . '/metadata';
      $oct_db_test_p = $oct_db_dirx . '/metadata.partial';
      $count = 0;
      while ((is_file($oct_db_test) || is_file($oct_db_test_p)) && $count <= 6) {
        $count++;
        sleep(10);
        drush_log(dt("MyQuick wait 10s for prev db-dump cleanup x @var times (max 6) in generate_dump", array('@var' => $count)), 'info');
      }

      if ($db_name) {
        $mycnf = $this->generate_mycnf();

        // mydumper and myloader connect with the admin credentials of the db
        // server THIS site subscribes to, taken from that server's master_db
        // ($this->creds): the identity every other database operation on this
        // service object already uses. The instance's .oN.pass.php used to be
        // read here instead; it always describes the master box's own server,
        // so a site on an additional db server had its dump taken from, and
        // its import loaded into, the wrong server. User and password are
        // resolved as a pair: a master_db missing either half falls back to
        // the site's own credentials together, never to an admin user with a
        // site password. The port comes from the server property rather than
        // from master_db, which the master password rotation rewrites without
        // a port.
        if (!empty($this->creds['user']) && !empty($this->creds['pass'])) {
          $oct_db_user = $this->creds['user'];
          $oct_db_pass = $this->creds['pass'];
        }
        else {
          $oct_db_user = $db_user;
          $oct_db_pass = $db_passwd;
        }
        $oct_db_host = empty($this->creds['host']) ? $db_host : $this->creds['host'];
        $oct_db_port = empty($this->server->db_port) ? $db_port : $this->server->db_port;

        if ($this->server->db_port == '6033') {
          if (is_readable('/opt/tools/drush/proxysql_adm_pwd.inc')) {
            include('/opt/tools/drush/proxysql_adm_pwd.inc');
            if ($writer_node_ip) {
              drush_log('Skip ProxySQL in generate_dump', 'notice');
              $oct_db_host = $writer_node_ip;
              $oct_db_port = '3306';
            }
            else {
              drush_log('Using ProxySQL in generate_dump', 'notice');
            }
          }
        }
      }
      else {
        drush_log(dt("MyQuick generate_dump mysql.php FAIL no db_name @var", array('@var' => $db_name)), 'info');
      }

      if (is_dir($oct_db_dirx)) {
        drush_log(dt("MyQuick generate_dump mysql.php delete @var", array('@var' => $oct_db_dirx)), 'info');
        _provision_recursive_delete($oct_db_dirx);
        drush_log(dt("MyQuick tmp_expim dir removed @var", array('@var' => $oct_db_dirx)), 'info');
      }

      if (!is_dir($oct_db_dirx)) {
        drush_log(dt("MyQuick generate_dump mysql.php create @var", array('@var' => $oct_db_dirx)), 'info');
        provision_file()->mkdir($oct_db_dirx)
          ->succeed('Created <code>@path</code>')
          ->fail('Could not create <code>@path</code>', 'DRUSH_PERM_ERROR');
      }

      $threads = provision_count_cpus();
      $threads = max(2, intval($threads / 4) + 1);
      drush_log(dt("MyQuick generate_dump mysql.php db_name @var", array('@var' => $db_name)), 'info');
      if (provision_file()->exists($myquick_creds_log)->status()) {
        drush_log(dt("MyQuick generate_dump mysql.php oct_db_user @var", array('@var' => $oct_db_user)), 'info');
        drush_log(dt("MyQuick generate_dump mysql.php oct_db_pass @var", array('@var' => $this->secret_hint($oct_db_pass))), 'info');
        drush_log(dt("MyQuick generate_dump mysql.php oct_db_host @var", array('@var' => $oct_db_host)), 'info');
        drush_log(dt("MyQuick generate_dump mysql.php oct_db_port @var", array('@var' => $oct_db_port)), 'info');
      }

      if ($this->broker_mode() && is_dir($oct_db_dirx) && $db_name) {
        // The broker dumps as root into its own staging and moves the
        // finished dump, the account's own, into this empty tmp_expim. The
        // objects' modes are read first, while this connection is live: it
        // sits idle through the dump.
        $modes = $this->mydumper_object_modes_read($db_name);
        $dumped = $this->broker_call('dump', array('--', $db_name));
        clearstatcache();
        if ($dumped && is_file($oct_db_dirx . '/metadata') && !$this->mydumper_object_modes_apply($modes, $oct_db_dirx)) {
          drush_log(dt("The stored objects of @db kept the dump's own sql_mode: an import of one made under another mode can fail or work otherwise.", array('@db' => $db_name)), 'warning');
        }
        if ((!$dumped || !is_file($oct_db_dirx . '/metadata')) && !drush_get_option('force', FALSE)) {
          drush_set_error('PROVISION_BACKUP_FAILED', dt('Database dump failed: %output', array('%output' => $dumped ? 'the dump carries no metadata marker' : $this->broker_failure())));
        }
        elseif ($dumped && is_file($oct_db_dirx . '/metadata')) {
          provision_expim_mark_store();
        }
      }
      elseif (is_dir($oct_db_dirx) &&
        $db_name &&
        $oct_db_user &&
        $oct_db_pass &&
        $oct_db_host &&
        $oct_db_port) {
        // Any non-transactional table makes mydumper abort the whole
        // database unless --trx-tables=0 is passed; InnoDB-only keeps the
        // fast consistent-snapshot path. Mirrors mysql_backup.sh; a failed
        // count degrades to the InnoDB-only behaviour.
        $trx_opt = '';
        $non_trx_result = $this->query("SELECT COUNT(*) FROM information_schema.TABLES WHERE TABLE_SCHEMA = '%s' AND TABLE_TYPE = 'BASE TABLE' AND ENGINE IS NOT NULL AND ENGINE NOT IN ('InnoDB')", $db_name);
        if ($non_trx_result && ($non_trx_row = $non_trx_result->fetch()) && intval($non_trx_row[0]) > 0) {
          $trx_opt = ' --trx-tables=0';
        }
        // The objects' modes are read now, while this connection is live: it
        // sits idle through the dump.
        $modes = $this->mydumper_object_modes_read($db_name);
        // mydumper 1.x fixed the adaptive chunker (0.21.x truncated a chunk's
        // file to 0 bytes when a split landed past the last existing key,
        // exiting clean), so on 1.x tables are chunked and dumped in parallel
        // again; older builds keep chunking off (--rows=-1). A fixed --rows=N
        // walks a sparse key span to inode exhaustion. Mirrors mysql_backup.sh.
        // The banner line starts with the tool's own version; the MySQL
        // version it was built against follows. drush merges stderr into the
        // captured output, so the match is anchored per line: a warning ahead
        // of the banner can neither hide it nor pass as a version.
        $rows_opt = ' --rows=-1';
        $md_major = 0;
        if (drush_shell_exec($mydumper_path . ' --version')) {
          $md_banner = implode("\n", drush_shell_exec_output());
          // The same test as the nightly dump's (mysql_backup.sh): 'v' required.
          if (preg_match('/^mydumper v([0-9]+)\./m', $md_banner, $md_m)) {
            $md_major = intval($md_m[1]);
          }
          if ($md_major >= 1) {
            $rows_opt = '';
          }
        }
        // Percona 5.7: the read lock without the backup lock (see
        // mydumper_backup_locks_option()); any other server as before.
        $locks_opt = $this->mydumper_backup_locks_option($mydumper_path);
        // A flush left waiting by a killed mydumper gives up after 90 s (see
        // mydumper_lockwait_option()).
        $lockwait_opt = $this->mydumper_lockwait_option($mydumper_path);
        // SECURITY: $db_name derives from alias context; $oct_db_* originate
        // in BOA root control files but may contain shell-special characters.
        // Escape every interpolated value with escapeshellarg().
        // mydumper runs in a session of its own with stdin closed: 1.x takes
        // SIGINT as a question, pausing every worker and asking on the output
        // captured here whether to cancel, and a pause as it takes the global
        // read lock keeps every write on the server waiting. A Ctrl-C at the
        // terminal of a backup run by hand then never reaches it.
        $command_head = 'setsid -w ' . $mydumper_path
          . $lockwait_opt
          . ' --database=' . escapeshellarg($db_name)
          . ' --host=' . escapeshellarg($oct_db_host)
          . ' --user=' . escapeshellarg($oct_db_user)
          . ' --password=' . escapeshellarg($oct_db_pass)
          . ' --port=' . escapeshellarg($oct_db_port)
          . ' --outputdir=' . escapeshellarg($oct_db_dirx)
          . $rows_opt . $this->mydumper_objects_option($mydumper_path) . $locks_opt
          . $this->db_tls_tool_option($mydumper_path, $oct_db_host)
          . ' --build-empty-files --threads=' . escapeshellarg($threads)
          . ' --long-query-guard=900 --clear' . $trx_opt . ' --verbose=3';
        // A run stopped at the global read lock (a long query elsewhere held
        // it past mydumper's 60 s wait) runs once more under locks on this
        // database's own tables: see mydumper_lock_all_option(). --clear
        // empties what the first run left.
        $lock_all_opt = '';
        $runs = 0;
        do {
          $runs++;
          $again = FALSE;
          $command = $command_head . $lock_all_opt . ' < /dev/null';
          if (provision_file()->exists($myquick_creds_log)->status()) {
            drush_log(dt("MyQuick generate_dump mysql.php Cmd @var", array('@var' => $this->masked_command($command, $oct_db_pass))), 'info');
          }
          $dump_exit = NULL;
          $success = provision_shell_exec_secret($command, array($oct_db_pass), NULL, $dump_exit);
          $dump_lines = drush_shell_exec_output();
          // A run whose only counted error is mydumper's own retried table
          // flush exits 1 with a whole dump, and one stopped by SIGTERM exits
          // 0 with a partial one: see mydumper_run_ok(). A simulated run has
          // no exit status and stands as it is.
          if (!is_null($dump_exit)) {
            $whole = $this->mydumper_run_ok($dump_exit, $dump_lines);
            if ($whole && !$success) {
              drush_log(dt('mydumper retried its table flush behind a long query and exited 1; the dump of @db is whole.', array('@db' => $db_name)), 'notice');
            }
            $success = $whole;
            if (!$success && $runs === 1 && $this->mydumper_global_lock_failed($dump_lines)) {
              $lock_all_opt = $this->mydumper_lock_all_option($mydumper_path, $md_major);
              if ($lock_all_opt !== '') {
                drush_log(dt('mydumper could not take the global read lock behind a long query; the dump of @db runs again under locks on its own tables.', array('@db' => $db_name)), 'notice');
                $again = TRUE;
              }
            }
          }
        } while ($again);

        if ((!$success || !is_file($oct_db_dirx . '/metadata')) && !drush_get_option('force', FALSE)) {
          // Never interpolate $command into messages: it carries --password.
          // A run that exits 0 without the final metadata marker still left
          // no restorable dump (killed mid-flight), so treat it as failed.
          // mydumper's Message lines are left out, as at --verbose=2, but the
          // ones that say the run was cancelled.
          $shown = array();
          foreach ((array) $dump_lines as $line) {
            if (strpos($line, '** Message: ') !== 0
              || preg_match('/^\*\* Message: (?:[0-9:.]+: )?(?:Shutting down gracefully|Thread [0-9]+: Process has been can?celled)$/', $line)) {
              $shown[] = $line;
            }
          }
          drush_set_error('PROVISION_BACKUP_FAILED', dt('Database dump failed: %output', array('%output' => join("\n", $shown))));
        }
        elseif ($success && !$this->mydumper_object_modes_apply($modes, $oct_db_dirx)) {
          drush_log(dt("The stored objects of @db kept the dump's own sql_mode: an import of one made under another mode can fail or work otherwise.", array('@db' => $db_name)), 'warning');
        }
        if ($success && is_file($oct_db_dirx . '/metadata')) {
          provision_expim_mark_store();
        }
      }
    }
    elseif (!empty($source_db)) {
      // The classic branch below dumps drush_get_option('db_name') with the
      // site's own credentials, never a named source database.
      drush_set_error('PROVISION_BACKUP_FAILED', dt('The database @db can only be dumped by the fast path.', array('@db' => $source_db)));
    }
    else {
      // Mixed copy-paste of drush_shell_exec and provision_shell_exec.
      //
      // A MySQL 8 client dumps column statistics by asking the server for
      // information_schema.COLUMN_STATISTICS, which exists only on MySQL 8;
      // against a MariaDB 11 server (which reports a version above that gate)
      // the whole dump fails with "Unknown table 'COLUMN_STATISTICS'". The
      // loose- prefix turns the option into a warning on the 5.7 client, which
      // does not know it, so the same command line works on both. The only
      // thing lost is the ANALYZE TABLE ... UPDATE HISTOGRAM statements, which
      // nothing here depends on.
      $cmd = sprintf("mysqldump --defaults-file=/dev/fd/3 %s --no-tablespaces --no-autocommit --skip-add-locks --single-transaction --quick --hex-blob --loose-skip-column-statistics%s %s", $gtid_option, $this->mysqldump_objects_option(drush_get_option('db_name')), escapeshellcmd(drush_get_option('db_name')));

      // Each routine takes its own utf8mb4 default along
      // (classic_dump_routine_lines()), read before the dump starts.
      $routine_state = $this->classic_dump_routine_state(drush_get_option('db_name'));

      // Fail if db file already exists.
      $dump_file = fopen(d()->site_path . '/database.sql', 'x');
      if ($dump_file === FALSE) {
        drush_set_error('PROVISION_BACKUP_FAILED', dt('Could not write database backup file mysqldump'));
      }
      else {
        $pipes = array();
        $descriptorspec = $this->generate_descriptorspec();
        $process = proc_open($cmd, $descriptorspec, $pipes);
        if (is_resource($process)) {
          fwrite($pipes[3], $this->generate_mycnf());
          fclose($pipes[3]);

          // At this point we have opened a pipe to that mysqldump command. Now
          // we want to read it one line at a time and do our replacements.
          while (($buffer = fgets($pipes[1], 4096)) !== FALSE) {
            $ends_line = substr($buffer, -1) === "\n";
            $this->filter_line($buffer);
            if ($buffer) {
              $buffer = $this->classic_dump_routine_lines($buffer, $routine_state);
            }
            $routine_state['start'] = $ends_line;
            // Write the resulting line in the backup file.
            if ($buffer) {
              // fwrite returns the byte count, and a SHORT write (disk full,
              // quota) returns a number smaller than the buffer rather than
              // FALSE -- which the old === FALSE test read as success and
              // then kept appending to, producing a silently truncated dump.
              $written = fwrite($dump_file, $buffer);
              if ($written === FALSE || $written < strlen($buffer)) {
                drush_set_error('PROVISION_BACKUP_FAILED', dt('Short or failed write to the database backup file (wrote %w of %n bytes) - the dump is truncated', array('%w' => ($written === FALSE ? 0 : $written), '%n' => strlen($buffer))));
                break;
              }
            }
          }
          // Close stdout.
          fclose($pipes[1]);
          // Catch errors returned by mysqldump.
          $err = fread($pipes[2], 4096);
          // Close stderr as well.
          fclose($pipes[2]);
          if (proc_close($process) != 0) {
            drush_set_error('PROVISION_BACKUP_FAILED', dt('Could not write database backup file mysqldump (command: %command) (error: %msg)', array('%msg' => $err, '%command' => $cmd)));
          }
        }
        else {
          drush_set_error('PROVISION_BACKUP_FAILED', dt('Could not run mysqldump for backups'));
        }
      }

      $dump_size_too_small = filesize(d()->site_path . '/database.sql') < 1024;
      if (($dump_size_too_small) && !drush_get_option('force', FALSE)) {
        drush_set_error('PROVISION_BACKUP_FAILED', dt('Could not generate database backup from mysqldump. (error: %msg)', array('%msg' => $err)));
      }
    }

    // The session sat idle through the dump, and a dump longer than the
    // server's wait_timeout finds it closed: drop it, so the caller's next
    // statement (the definer read of a carried-over database) opens a fresh
    // one through ensure_connected() instead of meeting '2006 MySQL server
    // has gone away'.
    $this->close();

    // Reset the umask to normal permissions.
    umask(0022);
  }

  /**
   * We go through all this trouble to hide the password from the commandline,
   * it's the most secure way (apart from writing a temporary file, which would
   * create conflicts in parallel runs)
   *
   * XXX: this needs to be refactored so it:
   *  - works even if /dev/fd/3 doesn't exist
   *  - has a meaningful name (we're talking about reading and writing
   * dumps here, really, or at least call mysql and mysqldump, not
   * just any command)
   *  - can be pushed upstream to drush (http://drupal.org/node/671906)
   */
  function safe_shell_exec($cmd, $db_host, $db_user, $db_passwd, $dump_file = NULL) {
    $mycnf = $this->generate_mycnf($db_host, $db_user, $db_passwd);
    $descriptorspec = $this->generate_descriptorspec($dump_file);
    $pipes = array();
    $process = proc_open($cmd, $descriptorspec, $pipes);
    $this->safe_shell_exec_output = '';
    if (is_resource($process)) {
      fwrite($pipes[3], $mycnf);
      fclose($pipes[3]);

      // Drain BOTH pipes concurrently. Reading stdout to EOF first deadlocks
      // as soon as the child writes more than one pipe buffer (64K on Linux)
      // to stderr: the child blocks writing stderr, we block reading stdout,
      // and neither side moves again. mysql --force on a bad dump emits one
      // ERROR line per statement, so filling stderr is the NORMAL failure
      // case here, not an exotic one.
      $this->safe_shell_exec_output = '';
      stream_set_blocking($pipes[1], 0);
      stream_set_blocking($pipes[2], 0);
      $open = array(1 => TRUE, 2 => TRUE);
      while ($open[1] || $open[2]) {
        $read = array();
        if ($open[1]) { $read[1] = $pipes[1]; }
        if ($open[2]) { $read[2] = $pipes[2]; }
        $write = NULL;
        $except = NULL;
        if (stream_select($read, $write, $except, 5) === FALSE) {
          break;
        }
        foreach ($read as $idx => $stream) {
          $chunk = fread($stream, 8192);
          if ($chunk === FALSE || $chunk === '') {
            if (feof($stream)) {
              $open[$idx] = FALSE;
            }
          }
          else {
            $this->safe_shell_exec_output .= $chunk;
          }
        }
      }
      // "It is important that you close any pipes before calling
      // proc_close in order to avoid a deadlock"
      fclose($pipes[1]);
      fclose($pipes[2]);
      $return_value = proc_close($process);
    }
    else {
      // XXX: failed to execute? unsure when this happens
      $return_value = -1;
    }
  return ($return_value == 0);
  }

  function utf8mb4_is_supported() {
    // Ensure that provision can connect to the database.
    if (!$this->connect()) {
      return FALSE;
    }

    // Ensure that the MySQL driver supports utf8mb4 encoding.
    $version = $this->conn->getAttribute(PDO::ATTR_CLIENT_VERSION);
    if (strpos($version, 'mysqlnd') !== FALSE) {
      // The mysqlnd driver supports utf8mb4 starting at version 5.0.9.
      $version = preg_replace('/^\D+([\d.]+).*/', '$1', $version);
      if (version_compare($version, '5.0.9', '<')) {
        return FALSE;
      }
    }
    else {
      // The libmysqlclient driver supports utf8mb4 starting at version 5.5.3.
      if (version_compare($version, '5.5.3', '<')) {
        return FALSE;
      }
    }

    // Ensure that the MySQL server supports large prefixes and utf8mb4.
    if ($this->broker_mode()) {
      return $this->broker_selftest('utf8mb4');
    }
    $dbname = uniqid(drush_get_option('aegir_db_prefix', 'site_'));
    $this->create_database($dbname);
    $success = $this->query("CREATE TABLE `%s`.`drupal_utf8mb4_test` (id VARCHAR(255), PRIMARY KEY(id(255))) CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci ROW_FORMAT=DYNAMIC", $dbname);
    if (!$this->drop_database($dbname)) {
      drush_log(dt("Failed to drop database @dbname", array('@dbname' => $dbname)), 'warning');
    }

    return ($success !== FALSE);
  }
}
