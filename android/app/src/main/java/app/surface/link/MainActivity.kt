package app.surface.link

import android.graphics.Color
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.text.InputType
import android.view.Gravity
import android.view.View
import android.widget.*
import androidx.appcompat.app.AppCompatActivity
import java.io.BufferedReader
import java.io.InputStreamReader
import java.io.PrintWriter
import java.net.InetSocketAddress
import java.net.Socket
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Surface Link - remote control for the Surface desktop host.
 *
 * Plain TCP, one command per line. The host sends widget definitions and live
 * values; this app renders them and sends back movement.
 */
class MainActivity : AppCompatActivity() {

    private val ui = Handler(Looper.getMainLooper())

    private lateinit var hostField: EditText
    private lateinit var portField: EditText
    private lateinit var connectButton: Button
    private lateinit var statusText: TextView
    private lateinit var widgetsBox: LinearLayout
    private lateinit var styleSpinner: Spinner
    private lateinit var clickSwitch: Switch
    private lateinit var bpmBar: SeekBar
    private lateinit var bpmLabel: TextView
    private lateinit var clickVol: SeekBar
    private lateinit var patternVol: SeekBar

    private var socket: Socket? = null
    private var writer: PrintWriter? = null
    private val connected = AtomicBoolean(false)
    private var readerThread: Thread? = null

    private val controls = HashMap<Int, View>()
    private val updatingFromHost = AtomicBoolean(false)
    private val styles = ArrayList<String>()
    private var suppressStyleCallback = false
    private var suppressMetronome = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(16), dp(16), dp(16), dp(16))
            setBackgroundColor(Color.parseColor("#050709"))
        }

        root.addView(TextView(this).apply {
            text = "SURFACE"
            setTextColor(Color.parseColor("#E7EDF0"))
            textSize = 22f
            letterSpacing = 0.18f
        })

        val connectRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(12), 0, dp(8))
        }

        hostField = EditText(this).apply {
            hint = "host IP"
            inputType = InputType.TYPE_CLASS_TEXT
            setTextColor(Color.parseColor("#E7EDF0"))
            setHintTextColor(Color.parseColor("#76838A"))
            setSingleLine()
        }

        portField = EditText(this).apply {
            inputType = InputType.TYPE_CLASS_NUMBER
            setText("45901")
            setTextColor(Color.parseColor("#E7EDF0"))
            setSingleLine()
        }

        connectButton = Button(this).apply {
            text = "Connect"
            setOnClickListener { if (connected.get()) disconnect() else connect() }
        }

        connectRow.addView(hostField, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 2f))
        connectRow.addView(portField, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        connectRow.addView(connectButton, LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT))
        root.addView(connectRow)

        statusText = TextView(this).apply {
            text = "Not connected"
            setTextColor(Color.parseColor("#76838A"))
            textSize = 12f
        }
        root.addView(statusText)

        // metronome panel
        val metro = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, dp(12), 0, dp(12))
        }

        clickSwitch = Switch(this).apply {
            text = "Metronome"
            setTextColor(Color.parseColor("#E7EDF0"))
            setOnCheckedChangeListener { _, on ->
                if (!suppressMetronome) send("click " + if (on) 1 else 0)
            }
        }
        metro.addView(clickSwitch)

        styleSpinner = Spinner(this)
        metro.addView(styleSpinner)

        bpmLabel = TextView(this).apply {
            text = "120 BPM"
            setTextColor(Color.parseColor("#2DD4BF"))
            textSize = 14f
        }
        metro.addView(bpmLabel)

        bpmBar = SeekBar(this).apply {
            max = 270
            progress = 90
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(bar: SeekBar?, value: Int, fromUser: Boolean) {
                    bpmLabel.text = "${value + 30} BPM"
                    if (fromUser) send("bpm ${value + 30}")
                }
                override fun onStartTrackingTouch(bar: SeekBar?) {}
                override fun onStopTrackingTouch(bar: SeekBar?) {}
            })
        }
        metro.addView(bpmBar)

        clickVol = SeekBar(this).apply {
            max = 150
            progress = 90
            setOnSeekBarChangeListener(simple { send("cv %.2f".format(it / 100f)) })
        }
        metro.addView(labelFor("Click volume"))
        metro.addView(clickVol)

        patternVol = SeekBar(this).apply {
            max = 150
            progress = 70
            setOnSeekBarChangeListener(simple { send("pv %.2f".format(it / 100f)) })
        }
        metro.addView(labelFor("Hats and bell"))
        metro.addView(patternVol)

        root.addView(metro)

        // widget area
        widgetsBox = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        val scroll = ScrollView(this)
        scroll.addView(widgetsBox)
        root.addView(scroll, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f))

        setContentView(root)

        styleSpinner.onItemSelectedListener = object : AdapterView.OnItemSelectedListener {
            override fun onItemSelected(parent: AdapterView<*>?, view: View?, position: Int, id: Long) {
                if (!suppressStyleCallback) send("style $position")
            }
            override fun onNothingSelected(parent: AdapterView<*>?) {}
        }
    }

    private fun labelFor(text: String) = TextView(this).apply {
        this.text = text
        setTextColor(Color.parseColor("#76838A"))
        textSize = 11f
    }

    private fun simple(onChange: (Int) -> Unit) = object : SeekBar.OnSeekBarChangeListener {
        override fun onProgressChanged(bar: SeekBar?, value: Int, fromUser: Boolean) {
            if (fromUser) onChange(value)
        }
        override fun onStartTrackingTouch(bar: SeekBar?) {}
        override fun onStopTrackingTouch(bar: SeekBar?) {}
    }

    private fun connect() {
        val host = hostField.text.toString().trim()
        val port = portField.text.toString().toIntOrNull() ?: 45901

        if (host.isEmpty()) {
            statusText.text = "Enter the host IP shown in Surface settings"
            return
        }

        statusText.text = "Connecting to $host:$port..."

        Thread {
            try {
                val s = Socket()
                s.connect(InetSocketAddress(host, port), 4000)
                socket = s
                writer = PrintWriter(s.getOutputStream(), true)
                connected.set(true)

                ui.post {
                    statusText.text = "Connected"
                    connectButton.text = "Disconnect"
                }

                val reader = BufferedReader(InputStreamReader(s.getInputStream()))
                readerThread = Thread {
                    try {
                        reader.forEachLine { handleLine(it) }
                    } catch (_: Exception) {
                    } finally {
                        ui.post { onDisconnected() }
                    }
                }.also { it.start() }
            } catch (e: Exception) {
                ui.post {
                    statusText.text = "Could not connect: ${e.message}"
                    connectButton.text = "Connect"
                }
            }
        }.start()
    }

    private fun disconnect() {
        connected.set(false)
        try { socket?.close() } catch (_: Exception) {}
        onDisconnected()
    }

    private fun onDisconnected() {
        connected.set(false)
        connectButton.text = "Connect"
        statusText.text = "Not connected"
    }

    private fun send(line: String) {
        if (!connected.get()) return
        try { writer?.println(line) } catch (_: Exception) { onDisconnected() }
    }

    private fun handleLine(line: String) {
        val parts = line.trim().split(" ")
        if (parts.isEmpty()) return

        ui.post {
            when (parts[0]) {
                "w" -> if (parts.size >= 4) addWidget(parts[1].toInt(), parts[2], parts.drop(3).joinToString(" "))
                "v" -> if (parts.size >= 3) setValue(parts[1].toInt(), parts[2].toFloat())
                "m" -> if (parts.size >= 6) setMetronome(parts)
                "s" -> if (parts.size >= 3) addStyle(parts[1].toInt(), parts.drop(2).joinToString(" "))
            }
        }
    }

    private fun addWidget(id: Int, type: String, label: String) {
        if (controls.containsKey(id)) return

        val row = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, dp(6), 0, dp(6))
        }

        row.addView(TextView(this).apply {
            text = label
            setTextColor(Color.parseColor("#E7EDF0"))
            textSize = 12f
        })

        when (type) {
            "button" -> {
                val button = Button(this).apply {
                    text = label
                    setOnClickListener { send("set $id 1") }
                }
                row.addView(button)
                controls[id] = button
            }
            else -> {
                val bar = SeekBar(this).apply {
                    max = 1000
                    setOnSeekBarChangeListener(simple { value -> send("set $id %.3f".format(value / 1000f)) })
                }
                row.addView(bar)
                controls[id] = bar
            }
        }

        widgetsBox.addView(row)
    }

    private fun setValue(id: Int, value: Float) {
        val view = controls[id] ?: return

        if (view is SeekBar) {
            val target = (value.coerceIn(0f, 1f) * 1000).toInt()

            if (kotlin.math.abs(view.progress - target) > 4) {
                updatingFromHost.set(true)
                view.progress = target
                updatingFromHost.set(false)
            }
        }
    }

    private fun addStyle(index: Int, name: String) {
        while (styles.size <= index) styles.add("")
        styles[index] = name

        val adapter = ArrayAdapter(this, android.R.layout.simple_spinner_dropdown_item, styles)
        styleSpinner.adapter = adapter
    }

    private fun setMetronome(parts: List<String>) {
        val on = parts[1] == "1"
        val bpm = parts[2].toIntOrNull() ?: 120
        val style = parts[3].toIntOrNull() ?: 0
        val cv = parts[4].toFloatOrNull() ?: 1f
        val pv = parts[5].toFloatOrNull() ?: 1f

        suppressMetronome = true
        clickSwitch.isChecked = on
        suppressMetronome = false

        bpmBar.progress = (bpm - 30).coerceIn(0, 270)
        bpmLabel.text = "$bpm BPM"

        suppressStyleCallback = true
        if (style < styles.size) styleSpinner.setSelection(style)
        suppressStyleCallback = false

        clickVol.progress = (cv * 100).toInt().coerceIn(0, 150)
        patternVol.progress = (pv * 100).toInt().coerceIn(0, 150)
    }

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density).toInt()

    override fun onDestroy() {
        disconnect()
        super.onDestroy()
    }
}
