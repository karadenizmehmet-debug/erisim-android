package io.github.dovecoteescapee.byedpi.activities

import android.Manifest
import android.annotation.SuppressLint
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.PackageManager
import android.net.VpnService
import android.os.Build
import android.os.Bundle
import android.util.Log
import android.view.Menu
import android.view.MenuItem
import android.widget.CheckBox
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.Toast
import androidx.appcompat.app.AlertDialog
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat
import androidx.lifecycle.lifecycleScope
import io.github.dovecoteescapee.byedpi.R
import io.github.dovecoteescapee.byedpi.data.*
import io.github.dovecoteescapee.byedpi.fragments.MainSettingsFragment
import io.github.dovecoteescapee.byedpi.databinding.ActivityMainBinding
import io.github.dovecoteescapee.byedpi.services.ServiceManager
import io.github.dovecoteescapee.byedpi.services.appStatus
import io.github.dovecoteescapee.byedpi.utility.*
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import java.io.IOException

class MainActivity : AppCompatActivity() {
    private lateinit var binding: ActivityMainBinding

    companion object {
        private val TAG: String = MainActivity::class.java.simpleName

        private fun collectLogs(): String? =
            try {
                Runtime.getRuntime()
                    .exec("logcat *:D -d")
                    .inputStream.bufferedReader()
                    .use { it.readText() }
            } catch (e: Exception) {
                Log.e(TAG, "Failed to collect logs", e)
                null
            }
    }

    private val vpnRegister =
        registerForActivityResult(ActivityResultContracts.StartActivityForResult()) {
            if (it.resultCode == RESULT_OK) {
                ServiceManager.start(this, Mode.VPN)
            } else {
                Toast.makeText(this, R.string.vpn_permission_denied, Toast.LENGTH_SHORT).show()
                updateStatus()
            }
        }

    private val logsRegister =
        registerForActivityResult(ActivityResultContracts.StartActivityForResult()) {
            lifecycleScope.launch(Dispatchers.IO) {
                val logs = collectLogs()

                if (logs == null) {
                    Toast.makeText(
                        this@MainActivity,
                        R.string.logs_failed,
                        Toast.LENGTH_SHORT
                    ).show()
                } else {
                    val uri = it.data?.data ?: run {
                        Log.e(TAG, "No data in result")
                        return@launch
                    }
                    contentResolver.openOutputStream(uri)?.use {
                        try {
                            it.write(logs.toByteArray())
                        } catch (e: IOException) {
                            Log.e(TAG, "Failed to save logs", e)
                        }
                    } ?: run {
                        Log.e(TAG, "Failed to open output stream")
                    }
                }
            }
        }

    private val receiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context?, intent: Intent?) {
            Log.d(TAG, "Received intent: ${intent?.action}")

            if (intent == null) {
                Log.w(TAG, "Received null intent")
                return
            }

            val senderOrd = intent.getIntExtra(SENDER, -1)
            val sender = Sender.entries.getOrNull(senderOrd)
            if (sender == null) {
                Log.w(TAG, "Received intent with unknown sender: $senderOrd")
                return
            }

            when (val action = intent.action) {
                STARTED_BROADCAST,
                STOPPED_BROADCAST -> updateStatus()

                FAILED_BROADCAST -> {
                    Toast.makeText(
                        context,
                        getString(R.string.failed_to_start, sender.name),
                        Toast.LENGTH_SHORT,
                    ).show()
                    updateStatus()
                }

                else -> Log.w(TAG, "Unknown action: $action")
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        binding = ActivityMainBinding.inflate(layoutInflater)
        setContentView(binding.root)

        val intentFilter = IntentFilter().apply {
            addAction(STARTED_BROADCAST)
            addAction(STOPPED_BROADCAST)
            addAction(FAILED_BROADCAST)
        }

        @SuppressLint("UnspecifiedRegisterReceiverFlag")
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            registerReceiver(receiver, intentFilter, RECEIVER_EXPORTED)
        } else {
            registerReceiver(receiver, intentFilter)
        }

        binding.statusButton.setOnClickListener {
            val (status, _) = appStatus
            when (status) {
                AppStatus.Halted -> start()
                AppStatus.Running -> stop()
            }
        }

        seedDefaultSites()
        renderSites()
        binding.btnAddSite.setOnClickListener { showAddSiteDialog() }
        updateStrategyButton()
        binding.btnStrategy.setOnClickListener {
            val next = currentStrategy() % STRATEGY_COUNT + 1
            getPreferences().edit().putInt(strategyKey, next).apply()
            updateStrategyButton()
            maybeNotifyRestart()
        }

        val theme = getPreferences()
            .getString("app_theme", null)
        MainSettingsFragment.setTheme(theme ?: "system")

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU &&
            ContextCompat.checkSelfPermission(
                this,
                Manifest.permission.POST_NOTIFICATIONS
            ) != PackageManager.PERMISSION_GRANTED
        ) {
            requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS), 1)
        }
    }

    override fun onResume() {
        super.onResume()
        updateStatus()
    }

    override fun onDestroy() {
        super.onDestroy()
        unregisterReceiver(receiver)
    }

    override fun onCreateOptionsMenu(menu: Menu?): Boolean {
        menuInflater.inflate(R.menu.menu_main, menu)
        return true
    }

    override fun onOptionsItemSelected(item: MenuItem): Boolean {
        val (status, _) = appStatus

        return when (item.itemId) {
            R.id.action_settings -> {
                if (status == AppStatus.Halted) {
                    val intent = Intent(this, SettingsActivity::class.java)
                    startActivity(intent)
                } else {
                    Toast.makeText(this, R.string.settings_unavailable, Toast.LENGTH_SHORT)
                        .show()
                }
                true
            }

            R.id.action_save_logs -> {
                val intent =
                    Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
                        addCategory(Intent.CATEGORY_OPENABLE)
                        type = "text/plain"
                        putExtra(Intent.EXTRA_TITLE, "byedpi.log")
                    }

                logsRegister.launch(intent)
                true
            }

            else -> super.onOptionsItemSelected(item)
        }
    }

    private fun start() {
        applyWhitelist()
        when (getPreferences().mode()) {
            Mode.VPN -> {
                val intentPrepare = VpnService.prepare(this)
                if (intentPrepare != null) {
                    vpnRegister.launch(intentPrepare)
                } else {
                    ServiceManager.start(this, Mode.VPN)
                }
            }

            Mode.Proxy -> ServiceManager.start(this, Mode.Proxy)
        }
    }

    private fun stop() {
        ServiceManager.stop(this)
    }

    private fun updateStatus() {
        val (status, mode) = appStatus

        Log.i(TAG, "Updating status: $status, $mode")

        val preferences = getPreferences()
        val proxyIp = preferences.getStringNotNull("byedpi_proxy_ip", "127.0.0.1")
        val proxyPort = preferences.getStringNotNull("byedpi_proxy_port", "1080")
        binding.proxyAddress.text = getString(R.string.proxy_address, proxyIp, proxyPort)

        when (status) {
            AppStatus.Halted -> {
                when (preferences.mode()) {
                    Mode.VPN -> {
                        binding.statusText.setText(R.string.vpn_disconnected)
                        binding.statusButton.setText(R.string.vpn_connect)
                    }

                    Mode.Proxy -> {
                        binding.statusText.setText(R.string.proxy_down)
                        binding.statusButton.setText(R.string.proxy_start)
                    }
                }
                binding.statusButton.isEnabled = true
            }

            AppStatus.Running -> {
                when (mode) {
                    Mode.VPN -> {
                        binding.statusText.setText(R.string.vpn_connected)
                        binding.statusButton.setText(R.string.vpn_disconnect)
                    }

                    Mode.Proxy -> {
                        binding.statusText.setText(R.string.proxy_up)
                        binding.statusButton.setText(R.string.proxy_stop)
                    }
                }
                binding.statusButton.isEnabled = true
            }
        }
    }

    // ---------- Site listesi (Erişim) ----------
    // Her satır: "domain|1" (aktif) veya "domain|0" (pasif)
    private val sitesKey = "erisim_sites"

    private fun loadSites(): MutableList<Pair<String, Boolean>> {
        val raw = getPreferences().getString(sitesKey, "") ?: ""
        val list = mutableListOf<Pair<String, Boolean>>()
        for (line in raw.split("\n")) {
            val t = line.trim()
            if (t.isEmpty()) continue
            val parts = t.split("|")
            val domain = parts[0].trim()
            if (domain.isEmpty()) continue
            val enabled = parts.getOrNull(1) != "0"
            list.add(domain to enabled)
        }
        return list
    }

    private fun saveSites(list: List<Pair<String, Boolean>>) {
        val raw = list.joinToString("\n") { "${it.first}|${if (it.second) "1" else "0"}" }
        getPreferences().edit().putString(sitesKey, raw).apply()
    }

    private fun seedDefaultSites() {
        val prefs = getPreferences()
        if (prefs.contains(sitesKey)) return
        val defaults = listOf(
            "scratch.mit.edu", "github.com", "githubusercontent.com",
            "pinterest.com", "pinimg.com"
        )
        saveSites(defaults.map { it to true })
    }

    private fun normalizeDomain(input: String): String {
        var d = input.trim()
        val p = d.indexOf("://")
        if (p >= 0) d = d.substring(p + 3)
        val sl = d.indexOf('/')
        if (sl >= 0) d = d.substring(0, sl)
        return d.trim()
    }

    private fun renderSites() {
        val container = binding.sitesContainer
        container.removeAllViews()
        val sites = loadSites()
        for ((index, site) in sites.withIndex()) {
            val row = layoutInflater.inflate(R.layout.item_site, container, false)
            val check = row.findViewById<CheckBox>(R.id.site_check)
            check.text = site.first
            check.isChecked = site.second
            check.setOnCheckedChangeListener { _, isChecked ->
                val cur = loadSites().toMutableList()
                if (index < cur.size) {
                    cur[index] = cur[index].first to isChecked
                    saveSites(cur)
                    maybeNotifyRestart()
                }
            }
            row.findViewById<com.google.android.material.button.MaterialButton>(R.id.site_delete)
                .setOnClickListener {
                    val cur = loadSites().toMutableList()
                    if (index < cur.size) {
                        cur.removeAt(index)
                        saveSites(cur)
                        renderSites()
                        maybeNotifyRestart()
                    }
                }
            container.addView(row)
        }
    }

    private fun showAddSiteDialog() {
        val input = EditText(this)
        input.hint = getString(R.string.add_site_hint)
        val pad = (16 * resources.displayMetrics.density).toInt()
        val wrap = LinearLayout(this)
        wrap.setPadding(pad, pad / 2, pad, 0)
        wrap.addView(input)
        AlertDialog.Builder(this)
            .setTitle(R.string.add_site_title)
            .setView(wrap)
            .setPositiveButton(R.string.add_site) { _, _ ->
                val domain = normalizeDomain(input.text.toString())
                if (domain.isNotEmpty()) {
                    val cur = loadSites().toMutableList()
                    if (cur.none { it.first.equals(domain, ignoreCase = true) }) {
                        cur.add(domain to true)
                        saveSites(cur)
                        renderSites()
                        maybeNotifyRestart()
                    }
                }
            }
            .setNegativeButton(android.R.string.cancel, null)
            .show()
    }

    private fun maybeNotifyRestart() {
        val (status, _) = appStatus
        if (status == AppStatus.Running) {
            Toast.makeText(this, R.string.restart_to_apply, Toast.LENGTH_SHORT).show()
        }
    }

    // ---------- Atlatma yöntemi ----------
    // Ağ (MEB filtresi) bir yöntemi yakalarsa kullanıcı sıradakini dener.
    private val strategyKey = "erisim_strategy"
    private val STRATEGY_COUNT = 4

    private fun currentStrategy(): Int =
        getPreferences().getInt(strategyKey, 1).coerceIn(1, STRATEGY_COUNT)

    private fun updateStrategyButton() {
        binding.btnStrategy.text =
            getString(R.string.strategy_label, currentStrategy(), STRATEGY_COUNT)
    }

    private fun applyStrategy(editor: android.content.SharedPreferences.Editor) {
        // Hepsinde TLS kaydı SNI'den bölünür, bölme konumu SNI'ye göre (+s)
        editor.putBoolean("byedpi_desync_https", true)
        editor.putBoolean("byedpi_desync_http", true)
        editor.putBoolean("byedpi_split_at_host", true)
        editor.putBoolean("byedpi_tlsrec_enabled", true)
        editor.putBoolean("byedpi_tlsrec_at_sni", true)
        editor.putString("byedpi_tlsrec_position", "1")
        editor.putString("byedpi_split_position", "1")
        editor.putBoolean("byedpi_host_mixed_case", false)
        when (currentStrategy()) {
            1 -> editor.putString("byedpi_desync_method", "disorder")
            2 -> {
                editor.putString("byedpi_desync_method", "fake")
                editor.putString("byedpi_fake_ttl", "8")
            }
            3 -> {
                editor.putString("byedpi_desync_method", "split")
                editor.putBoolean("byedpi_host_mixed_case", true)
            }
            else -> editor.putString("byedpi_desync_method", "disoob")
        }
    }

    // Aktif siteleri ByeDPI whitelist'ine yaz, whitelist modunu aç
    private fun applyWhitelist() {
        val enabled = loadSites().filter { it.second }.map { it.first }
        val prefs = getPreferences()
        val editor = prefs.edit()
        editor.putBoolean("byedpi_enable_cmd_settings", false)
        applyStrategy(editor)
        if (enabled.isEmpty()) {
            editor.putString("byedpi_hosts_mode", "disable")
        } else {
            editor.putString("byedpi_hosts_mode", "whitelist")
            editor.putString("byedpi_hosts_whitelist", enabled.joinToString("\n"))
        }
        editor.apply()
    }

}
