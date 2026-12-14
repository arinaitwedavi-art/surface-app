package app.surface.link

import android.app.AlertDialog
import android.content.Context
import android.media.midi.MidiDevice
import android.media.midi.MidiDeviceInfo
import android.media.midi.MidiManager
import android.media.midi.MidiOutputPort
import android.media.midi.MidiReceiver
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.text.InputType
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.*
import androidx.appcompat.app.AppCompatActivity
import java.io.BufferedReader
import java.io.InputStreamReader
import java.io.PrintWriter
import java.net.InetSocketAddress
import java.net.Socket
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Surface Link: remote surface for the Surface desktop host.
 *
 * Widgets arrive as `w <id> <type> <label>` and update as `v <id> <value>`.
 * Movement goes back as `set <id> <value>`. USB MIDI controllers are forwarded
 * as `cc <channel> <cc> <value>` and follow the desktop's learn mappings.
 */
class MainActivity : AppCompatActivity() {

    private val ui = Handler(Looper.getMainLooper())

    private lateinit var hostField: EditText
    private lateinit var connectButton: Button
    private lateinit var statusText: TextView
    private lateinit var statusDot: View

    private lateinit var metroSwitch: Switch
    private lateinit var bpmBar: SeekBar
    private lateinit var bpmValue: TextView
    private lateinit var styleSpinner: Spinner
    private lateinit var clickVol: SeekBar
    private lateinit var patternVol: SeekBar

    private lateinit var faderRow: LinearLayout
    private lateinit var knobRow: LinearLayout
    private lateinit var padRow: LinearLayout

    private var socket: Socket? = null
    private var writer: PrintWriter? = null
    private val writeLock = Any()
    private val connected = AtomicBoolean(false)
    private var wantConnection = false
    private var reconnectScheduled = false

    private val faders = HashMap<Int, FaderView>()
    private val knobs = HashMap<Int, KnobView>()
    private val pads = HashMap<Int, PadView>()

    private val styles = ArrayList<String>()
    private var suppressMetronome = false
    private var suppressStyle = false

    private var midiManager: MidiManager? = null
    private var midiDevice: MidiDevice? = null
    private var midiPort: MidiOutputPort? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Palette.bg)
            setPadding(d(16), d(14), d(16), d(8))
        }

        // header
        val header = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        header.addView(TextView(this).apply {
            text = "SURFACE"
            setTextColor(Palette.text)
            textSize = 18f
            letterSpacing = 0.22f
            typeface = android.graphics.Typeface.create("sans-serif-medium", android.graphics.Typeface.NORMAL)
        }, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))

        statusDot = View(this).apply {
            setBackgroundColor(ColorCompat.dim())
            layoutParams = LinearLayout.LayoutParams(d(10), d(10)).apply { marginEnd = d(8) }
        }
        header.addView(statusDot)

        statusText = TextView(this).apply {
            text = "offline"
            setTextColor(Palette.dim)
            textSize = 11f
        }
        header.addView(statusText)
        root.addView(header)

        // connection row
        val connectRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, d(12), 0, 0)
            gravity = Gravity.CENTER_VERTICAL
        }

        hostField = EditText(this).apply {
            hint = "host ip"
            inputType = InputType.TYPE_CLASS_TEXT
            setTextColor(Palette.text)
            setHintTextColor(Palette.dim)
            setSingleLine()
            textSize = 14f
        }
        connectRow.addView(hostField, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))

        connectButton = Button(this).apply {
            text = "Connect"
            setOnClickListener {
                val host = hostField.text.toString().trim()
                if (host.isEmpty()) return@setOnClickListener
                getSharedPreferences("surface", Context.MODE_PRIVATE).edit()
                    .putString("host", host).apply()
                if (connected.get()) { wantConnection = false; closeSocket(); setStatus("offline", false) }
                else { wantConnection = true; connect(host) }
            }
        }
        connectRow.addView(connectButton)
        root.addView(connectRow)

        val usbButton = Button(this).apply {
            text = "USB MIDI"
            setOnClickListener { chooseUsbMidi() }
        }
        root.addView(usbButton, LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT))

        // metronome card
        val metro = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Palette.panel)
            setPadding(d(12), d(10), d(12), d(10))
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT).apply { topMargin = d(10) }
        }

        val metroHeader = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        metroSwitch = Switch(this).apply {
            text = "Metronome"
            setTextColor(Palette.text)
            setOnCheckedChangeListener { _, on -> if (!suppressMetronome) send("click " + if (on) 1 else 0) }
        }
        metroHeader.addView(metroSwitch, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))

        bpmValue = TextView(this).apply {
            text = "120 BPM"
            setTextColor(Palette.accent)
            textSize = 14f
        }
        metroHeader.addView(bpmValue)
        metro.addView(metroHeader)

        bpmBar = SeekBar(this).apply {
            max = 270
            progress = 90
            setOnSeekBarChangeListener(simpleSeek { value -> bpmValue.text = "${value + 30} BPM"; send("bpm ${value + 30}") })
        }
        metro.addView(bpmBar)

        styleSpinner = Spinner(this)
        metro.addView(styleSpinner)

        clickVol = volumeRow(metro, "Click volume", 90) { send("cv %.2f".format(it / 100f)) }
        patternVol = volumeRow(metro, "Hats and bell", 70) { send("pv %.2f".format(it / 100f)) }

        root.addView(metro)

        styleSpinner.onItemSelectedListener = object : AdapterView.OnItemSelectedListener {
            override fun onItemSelected(parent: AdapterView<*>?, view: View?, position: Int, id: Long) {
                if (!suppressStyle) send("style $position")
            }
            override fun onNothingSelected(parent: AdapterView<*>?) {}
        }

        // widget rows
        faderRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        knobRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        padRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }

        val scroller = ScrollView(this)
        val column = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }

        column.addView(horizontal(faderRow))
        column.addView(horizontal(knobRow))
        column.addView(horizontal(padRow))
        scroller.addView(column)

        root.addView(scroller, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f))

        setContentView(root)

        midiManager = getSystemService(Context.MIDI_SERVICE) as? MidiManager

        hostField.setText(getSharedPreferences("surface", Context.MODE_PRIVATE).getString("host", ""))
        setStatus("offline", false)
    }

    // ---------------------------------------------------------------- UI helpers

    private fun d(value: Int): Int = (value * resources.displayMetrics.density).toInt()

    private fun horizontal(inner: View): View =
        HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
            addView(inner, ViewGroup.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT))
        }

    private fun simpleSeek(onChange: (Int) -> Unit) = object : SeekBar.OnSeekBarChangeListener {
        override fun onProgressChanged(bar: SeekBar?, value: Int, fromUser: Boolean) {
            if (fromUser) onChange(value)
        }
        override fun onStartTrackingTouch(bar: SeekBar?) {}
        override fun onStopTrackingTouch(bar: SeekBar?) {}
    }

    private fun volumeRow(parent: LinearLayout, label: String, initial: Int, onChange: (Int) -> Unit): SeekBar {
        parent.addView(TextView(this).apply {
            text = label
            setTextColor(Palette.dim)
            textSize = 10f
            setPadding(0, d(6), 0, 0)
        })

        val bar = SeekBar(this).apply {
            max = 150
            progress = initial
            setOnSeekBarChangeListener(simpleSeek(onChange))
        }
        parent.addView(bar)
        return bar
    }

    private fun setStatus(text: String, isConnected: Boolean) {
        statusText.text = text
        statusDot.setBackgroundColor(if (isConnected) Palette.accent else Palette.dim)
        connectButton.text = if (isConnected) "Disconnect" else "Connect"
    }

    // ------------------------------------------------------------------- socket

    private fun connect(host: String) {
        if (connected.get()) return
        setStatus("connecting…", false)

        Thread {
            try {
                val s = Socket()
                s.connect(InetSocketAddress(host, 45901), 3500)
                s.tcpNoDelay = true

                socket = s
                writer = PrintWriter(s.getOutputStream(), true)
                connected.set(true)

                ui.post { setStatus("online", true) }

                val reader = BufferedReader(InputStreamReader(s.getInputStream()))
                try {
                    while (true) {
                        val line = reader.readLine() ?: break
                        handleLine(line)
                    }
                } catch (_: Exception) {
                }

                ui.post {
                    connected.set(false)
                    setStatus("offline", false)

                    if (wantConnection)
                        scheduleReconnect()
                }
            } catch (e: Exception) {
                ui.post {
                    connected.set(false)
                    setStatus("no connection", false)

                    if (wantConnection)
                        scheduleReconnect()
                }
            }
        }.start()
    }

    private fun scheduleReconnect() {
        if (reconnectScheduled) return
        reconnectScheduled = true

        ui.postDelayed({
            reconnectScheduled = false
            if (wantConnection && !connected.get()) {
                val host = hostField.text.toString().trim()
                if (host.isNotEmpty()) connect(host)
            }
        }, 1500)
    }

    private fun closeSocket() {
        wantConnection = false
        connected.set(false)
        try { socket?.close() } catch (_: Exception) {}
        socket = null
        writer = null
    }

    private fun send(line: String) {
        if (!connected.get()) return

        synchronized(writeLock) {
            try {
                writer?.println(line)
            } catch (_: Exception) {
                connected.set(false)
            }
        }
    }

    // ----------------------------------------------------------------- protocol

    private fun handleLine(line: String) {
        val parts = line.trim().split(" ")
        if (parts.isEmpty()) return

        ui.post {
            when (parts[0]) {
                "w" -> if (parts.size >= 4) addWidget(parts[1].toIntOrNull() ?: -1, parts[2], parts.drop(3).joinToString(" "))
                "v" -> if (parts.size >= 3) setValue(parts[1].toIntOrNull() ?: -1, parts[2].toFloatOrNull() ?: 0f)
                "m" -> if (parts.size >= 6) applyMetronome(parts)
                "s" -> if (parts.size >= 3) addStyle(parts[1].toIntOrNull() ?: 0, parts.drop(2).joinToString(" "))
            }
        }
    }

    private fun addWidget(id: Int, type: String, label: String) {
        if (id < 0) return

        when (type) {
            "fader" -> {
                if (faders.containsKey(id)) return
                val view = FaderView(this).apply {
                    this.label = label
                    colour = Palette.widgetColours[id % Palette.widgetColours.size]
                    onValueChange = { send("set $id %.3f".format(it)) }
                }
                faders[id] = view
                faderRow.addView(view, LinearLayout.LayoutParams(d(104), d(300)).apply { marginEnd = d(6) })
            }
            "knob" -> {
                if (knobs.containsKey(id)) return
                val view = KnobView(this).apply {
                    this.label = label
                    colour = Palette.widgetColours[id % Palette.widgetColours.size]
                    onValueChange = { send("set $id %.3f".format(it)) }
                }
                knobs[id] = view
                knobRow.addView(view, LinearLayout.LayoutParams(d(108), d(108)).apply { marginEnd = d(6) })
            }
            "button" -> {
                if (pads.containsKey(id)) return
                val view = PadView(this).apply {
                    this.label = label
                    colour = Palette.widgetColours[id % Palette.widgetColours.size]
                    onToggle = { on -> send("set $id " + if (on) "1" else "0") }
                }
                pads[id] = view
                padRow.addView(view, LinearLayout.LayoutParams(d(112), d(44)).apply { marginEnd = d(6) })
            }
        }
    }

    private fun setValue(id: Int, value: Float) {
        faders[id]?.let { if (!it.isAdjusting) it.value = value }
        knobs[id]?.let { if (!it.isAdjusting) it.value = value }
    }

    private fun addStyle(index: Int, name: String) {
        while (styles.size <= index) styles.add("")
        styles[index] = name

        suppressStyle = true
        styleSpinner.adapter = ArrayAdapter(this, android.R.layout.simple_spinner_dropdown_item, styles)
        suppressStyle = false
    }

    private fun applyMetronome(parts: List<String>) {
        val on = parts[1] == "1"
        val bpm = parts[2].toIntOrNull() ?: 120
        val style = parts[3].toIntOrNull() ?: 0
        val cv = parts[4].toFloatOrNull() ?: 1f
        val pv = parts[5].toFloatOrNull() ?: 1f

        suppressMetronome = true
        metroSwitch.isChecked = on
        suppressMetronome = false

        if (!bpmBar.isPressed) {
            bpmBar.progress = (bpm - 30).coerceIn(0, 270)
            bpmValue.text = "$bpm BPM"
        }

        if (style < styles.size) {
            suppressStyle = true
            styleSpinner.setSelection(style)
            suppressStyle = false
        }

        if (!clickVol.isPressed) clickVol.progress = (cv * 100).toInt().coerceIn(0, 150)
        if (!patternVol.isPressed) patternVol.progress = (pv * 100).toInt().coerceIn(0, 150)
    }

    // ----------------------------------------------------------------- USB MIDI

    private fun chooseUsbMidi() {
        val manager = midiManager ?: return
        val devices = manager.devices

        if (devices.isEmpty()) {
            Toast.makeText(this, "No USB MIDI devices", Toast.LENGTH_SHORT).show()
            return
        }

        val names = devices.map { it.properties.getString(MidiDeviceInfo.PROPERTY_NAME) ?: "MIDI device" }

        AlertDialog.Builder(this)
            .setTitle("USB MIDI input")
            .setItems(names.toTypedArray()) { _, which -> openUsbMidi(devices[which]) }
            .setNegativeButton("Cancel", null)
            .show()
    }

    private fun openUsbMidi(info: MidiDeviceInfo) {
        val manager = midiManager ?: return

        midiPort?.close()
        midiDevice?.close()

        manager.openDevice(info, { device ->
            if (device == null) return@openDevice

            midiDevice = device
            val port = device.openOutputPort(0) ?: return@openDevice
            midiPort = port

            port.connect(object : MidiReceiver() {
                override fun onSend(data: ByteArray, offset: Int, count: Int, timestamp: Long) {
                    var i = offset
                    while (i + 2 < offset + count) {
                        val status = data[i].toInt() and 0xFF
                        if (status in 0xB0..0xBF) {
                            val cc = data[i + 1].toInt() and 0x7F
                            val value = data[i + 2].toInt() and 0x7F
                            send("cc ${(status and 0x0F) + 1} $cc $value")
                            i += 3
                        } else {
                            i += 1
                        }
                    }
                }
            })

            ui.post { Toast.makeText(this, "USB MIDI connected", Toast.LENGTH_SHORT).show() }
        }, ui)
    }

    override fun onDestroy() {
        closeSocket()
        midiPort?.close()
        midiDevice?.close()
        super.onDestroy()
    }
}

/** Avoids importing android.graphics.Color just for one constant. */
object ColorCompat {
    fun dim(): Int = Palette.dim
}
