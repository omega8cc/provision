<?php

// simple wrapper class for PDO based db services

class Provision_Service_db_pdo extends Provision_Service_db {
  public $PDO_type = 'mysql';
  public $conn;
  private $dsn;

  function init_server() {
    parent::init_server();

    $this->dsn = sprintf("%s:host=%s", $this->PDO_type,  $this->creds['host']);
    if ($this->has_port) {
      $this->dsn = "{$this->dsn};port={$this->server->db_port}";
    }

    if ($this->server->db_port == '6033') {
      if (is_readable('/opt/tools/drush/proxysql_adm_pwd.inc')) {
        include('/opt/tools/drush/proxysql_adm_pwd.inc');
        if ($writer_node_ip) {
          drush_log('Skip ProxySQL in Provision_Service_db_pdo', 'notice');
          $this->dsn = sprintf("%s:host=%s", $this->PDO_type,  $writer_node_ip);
          $this->dsn = "{$this->dsn};port=3306";
        }
        else {
          drush_log('Using ProxySQL in Provision_Service_db_pdo', 'notice');
        }
      }
    }

    drush_log('DSN in Provision_Service_db_pdo', 'notice');
    drush_log($this->dsn, 'notice');
  }

  /**
   * @param bool $quiet
   *   A refused connect sets no error, for a caller that can go on without a
   *   session: under the panel a set error reaches the task's parent at once
   *   as a backend packet, and nothing here can take it back.
   */
  function connect($quiet = FALSE) {
    $user = isset($this->creds['user']) ? $this->creds['user'] : '';
    $pass = isset($this->creds['pass']) ? $this->creds['pass'] : '';
    $options = [];

    // PDO::MYSQL_ATTR_GET_SERVER_PUBLIC_KEY is required for caching_sha2_password
    // (default in MySQL/Percona 8.0+) when connecting over TCP rather than a Unix
    // socket. Allows PDO to fetch the server's RSA public key for password exchange
    // without requiring SSL. Guarded by defined() because the constant is only
    // present when pdo_mysql is built against mysqlnd or libmysqlclient 8.0+;
    // absent on older libmysqlclient builds even with recent PHP versions.
    if (defined('PDO::MYSQL_ATTR_GET_SERVER_PUBLIC_KEY')) {
      $options[PDO::MYSQL_ATTR_GET_SERVER_PUBLIC_KEY] = TRUE;
    }
    $this->tls_options($options);

    drush_command_invoke_all_ref('provision_db_options_alter', $options, $this->dsn);
    try {
      $this->conn = new PDO($this->dsn, $user, $pass, $options);
      return $this->conn;
    }
    catch (PDOException $e) {
      return $quiet ? FALSE : drush_set_error('PROVISION_DB_CONNECT_FAIL', $e->getMessage());
    }
  }

  /**
   * Adds the CA a remote database server's certificate is checked against.
   *
   * Only for the host provision_db_tls_ca() names. mysqlnd then checks the
   * certificate and that it names the host it connects to; a server whose
   * certificate does not check refuses the link instead of taking it plain.
   * A PHP below 7.2 cannot open that TLS, so its link stays as it was, with a
   * warning. $host is another host than this service's own.
   */
  function tls_options(&$options, $host = NULL) {
    if ($host === NULL) {
      $host = isset($this->creds['host']) ? $this->creds['host'] : '';
    }
    $ca = function_exists('provision_db_tls_ca') ? provision_db_tls_ca($host) : FALSE;
    if ($ca === FALSE) {
      return;
    }
    if (!provision_db_tls_php_ok()) {
      drush_log(dt('The database link to @host is not checked over TLS: PHP @php cannot open TLS 1.2.', array('@host' => $host, '@php' => PHP_VERSION)), 'warning');
      return;
    }
    $options[provision_db_tls_pdo_key()] = $ca;
  }

  /**
   * Whether a session opened now would log the warning of tls_options(); FALSE
   * while one is open, which has logged it. For a caller that only asks the
   * server something its task can do without.
   */
  function connect_would_warn() {
    $host = isset($this->creds['host']) ? $this->creds['host'] : '';
    return is_null($this->conn) && function_exists('provision_db_tls_ca')
      && provision_db_tls_ca($host) !== FALSE && !provision_db_tls_php_ok();
  }

  function ensure_connected() {
    if (is_null($this->conn)) {
      $this->connect();
    }
  }

  function close() {
    $this->conn = NULL;
  }

  function query($query) {
    $args = func_get_args();
    array_shift($args);
    if (isset($args[0]) and is_array($args[0])) { // 'All arguments in one array' syntax
      $args = $args[0];
    }
    $this->ensure_connected();
    if (!$this->conn) {
      // The connect was refused and set its own error: no session to quote
      // or query through.
      return FALSE;
    }
    $this->query_callback($args, TRUE);
    $query = preg_replace_callback(PROVISION_QUERY_REGEXP, array($this, 'query_callback'), $query);

    try {
      $result = $this->conn->query($query);
    }
    catch (PDOException $e) {
      drush_log($e->getMessage(), 'warning');
      return FALSE;
    }

    if (!$result) {
      $error = [];
      list($error['@sql_error'], $error['@driver_error'], $error['@error_message']) = $this->conn->errorInfo();
      drush_log(dt('Database query returned: @sql_error[@driver_error]: @error_message', $error), 'notice');
    }

    return $result;
  }

  function query_callback($match, $init = FALSE) {
    static $args = NULL;
    if ($init) {
      $args = $match;
      return;
    }

    switch ($match[1]) {
      case '%d': // We must use type casting to int to convert FALSE/NULL/(TRUE?)
        return (int) array_shift($args); // We don't need db_escape_string as numbers are db-safe
      case '%s':
        return substr($this->conn->quote(array_shift($args)), 1, -1);
      case '%%':
        return '%';
      case '%f':
        return (float) array_shift($args);
      case '%b': // binary data
        return $this->conn->quote(array_shift($args));
    }

  }

  function database_exists($name) {
    $dsn = $this->dsn . ';dbname=' . $name;
    $options = [];
    if (defined('PDO::MYSQL_ATTR_GET_SERVER_PUBLIC_KEY')) {
      $options[PDO::MYSQL_ATTR_GET_SERVER_PUBLIC_KEY] = TRUE;
    }
    $this->tls_options($options);
    drush_command_invoke_all_ref('provision_db_options_alter', $options, $dsn);
    $user = isset($this->creds['user']) ? $this->creds['user'] : '';
    $pass = isset($this->creds['pass']) ? $this->creds['pass'] : '';
    try {
      // Try to connect to the DB to test if it exists.
      $conn = new PDO($dsn, $user, $pass, $options);
      // Free the $conn memory.
      $conn = NULL;
      return TRUE;
    }
    catch (PDOException $e) {
      drush_log('PDOException in database_exists', 'notice');
      drush_log($e->getMessage(), 'notice');
      return FALSE;
    }
  }

  /**
   * What the server answers a login that opens a database.
   *
   * @return int
   *   0 when it opens, the error's number, or -1 for an error without one.
   */
  function login_answer($host, $port, $user, $pass, $name) {
    $dsn = sprintf('%s:host=%s', $this->PDO_type, $host);
    if ((int) $port > 0) {
      $dsn .= ';port=' . (int) $port;
    }
    $dsn .= ';dbname=' . $name;
    $options = array(PDO::ATTR_TIMEOUT => 10);
    if (defined('PDO::MYSQL_ATTR_GET_SERVER_PUBLIC_KEY')) {
      $options[PDO::MYSQL_ATTR_GET_SERVER_PUBLIC_KEY] = TRUE;
    }
    $this->tls_options($options, $host);
    drush_command_invoke_all_ref('provision_db_options_alter', $options, $dsn);
    try {
      // An authentication method this PHP lacks is a PHP warning as well.
      $conn = @new PDO($dsn, $user, $pass, $options);
      $conn = NULL;
      return 0;
    }
    catch (PDOException $e) {
      $code = (int) $e->getCode();
      return $code > 0 ? $code : -1;
    }
  }

  /**
   * Whether the server refuses a site's recorded login to its own database on
   * every way the site could take (see provision_db_login_refused()).
   *
   * The drop and the dump run on this service's server. A host the site
   * records that is another one (the old name of a box that was renamed, the
   * server an account was moved from) has no say about the database here.
   *
   * Behind ProxySQL, which refuses a login it does not know by itself, the
   * database server behind it is asked as well; where that one is not known,
   * nothing is refused.
   *
   * @param array $creds
   *   The db_* values the site's drushrc.php records.
   */
  function site_login_refused($creds) {
    $host = empty($creds['db_host']) ? 'localhost' : $creds['db_host'];
    $port = empty($creds['db_port']) ? $this->server->db_port : $creds['db_port'];
    $own = empty($this->creds['host']) ? 'localhost' : $this->creds['host'];
    $names = array(strtolower($own));
    if (!empty($this->server->remote_host)) {
      $names[] = strtolower($this->server->remote_host);
    }
    $ways = array($own . ' ' . $this->server->db_port => array($own, $this->server->db_port));
    if (in_array(strtolower($host), $names, TRUE) || (provision_is_local_host($host) && provision_is_local_host($own))) {
      $ways[$host . ' ' . $port] = array($host, $port);
    }
    else {
      $port = $this->server->db_port;
    }
    if ((string) $port === '6033' || (string) $this->server->db_port === '6033') {
      $writer_node_ip = '';
      if (is_readable('/opt/tools/drush/proxysql_adm_pwd.inc')) {
        include('/opt/tools/drush/proxysql_adm_pwd.inc');
      }
      if (empty($writer_node_ip)) {
        return FALSE;
      }
      $ways[$writer_node_ip . ' 3306'] = array($writer_node_ip, '3306');
    }
    elseif (provision_is_local_host($own)) {
      // PDO takes localhost for the socket, whatever the port.
      $ways['localhost ' . $port] = array('localhost', $port);
      $ways['127.0.0.1 ' . $port] = array('127.0.0.1', $port);
    }
    $logins = array(array($creds['db_user'], $creds['db_passwd']));
    $decoded = array(urldecode($creds['db_user']), urldecode($creds['db_passwd']));
    if ($decoded !== $logins[0]) {
      $logins[] = $decoded;
    }
    foreach ($ways as $way) {
      foreach ($logins as $login) {
        $answer = $this->login_answer($way[0], $way[1], $login[0], $login[1], $creds['db_name']);
        if ($answer !== 1045 && $answer !== 1044) {
          return FALSE;
        }
      }
    }
    return TRUE;
  }
}
