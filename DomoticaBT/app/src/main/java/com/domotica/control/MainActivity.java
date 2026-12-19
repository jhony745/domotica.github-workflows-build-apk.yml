package com.domotica.control;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothSocket;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputFilter;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CompoundButton;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.lang.reflect.Method;
import java.nio.charset.Charset;
import java.util.ArrayList;
import java.util.List;
import java.util.Set;
import java.util.UUID;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * App de control del sistema domótico (Arduino Mega 2560 + HC-05).
 * Se conecta por Bluetooth clásico (perfil serie SPP) a un módulo
 * previamente emparejado y envía comandos de texto terminados en '\n'.
 */
@SuppressLint({"MissingPermission", "SetTextI18n"})
public class MainActivity extends Activity {

    private static final UUID SPP_UUID = UUID.fromString("00001101-0000-1000-8000-00805F9B34FB");
    private static final int REQ_PERMISOS = 1;
    private static final int REQ_ACTIVAR_BT = 2;
    private static final long PERIODO_ESTADO_MS = 4000;

    private static final String[] AMBIENTES = {
            "Habitación", "Sala", "Cocina", "Cochera", "Baño", "Sala de control", "Exterior"};
    private static final boolean[] LUZ_PWM = {true, true, true, true, false, true, false};

    private static final int AZUL = Color.parseColor("#1F4E79");
    private static final int VERDE = Color.parseColor("#2E7D32");
    private static final int ROJO = Color.parseColor("#C62828");
    private static final int GRIS = Color.parseColor("#757575");

    // ---- Bluetooth ----
    private BluetoothAdapter adapter;
    private volatile BluetoothSocket socket;
    private volatile OutputStream salida;
    private volatile boolean conectado = false;
    private final ExecutorService escritor = Executors.newSingleThreadExecutor();
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final List<BluetoothDevice> dispositivos = new ArrayList<>();

    // ---- Vistas ----
    private Spinner spDispositivos;
    private Button btnConectar;
    private TextView tvConexion;
    private TextView tvTemp, tvHum, tvCo2, tvRiegoActivo, tvFuego;
    private final TextView[] tvLuz = new TextView[7];
    private Switch swRiego, swIncendio;
    private EditText etClave, etRiegoOn, etRiegoOff, etExtOn, etExtOff, etComando;
    private TextView tvLog;
    private ScrollView scrollLog;
    private boolean actualizandoSwitches = false;

    private final Runnable pedirEstado = new Runnable() {
        @Override
        public void run() {
            if (conectado) {
                enviar("STATUS");
                ui.postDelayed(this, PERIODO_ESTADO_MS);
            }
        }
    };

    // =====================================================================
    // Ciclo de vida
    // =====================================================================

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(construirInterfaz());

        BluetoothManager bm = (BluetoothManager) getSystemService(Context.BLUETOOTH_SERVICE);
        adapter = (bm != null) ? bm.getAdapter() : null;
        if (adapter == null) {
            aviso("Este teléfono no tiene Bluetooth");
            btnConectar.setEnabled(false);
            return;
        }
        if (tienePermisos()) prepararBluetooth();
        else pedirPermisos();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        ui.removeCallbacks(pedirEstado);
        cerrarConexion();
        escritor.shutdownNow();
    }

    private boolean tienePermisos() {
        return Build.VERSION.SDK_INT < 31
                || checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED;
    }

    private void pedirPermisos() {
        if (Build.VERSION.SDK_INT >= 31) {
            requestPermissions(new String[]{Manifest.permission.BLUETOOTH_CONNECT}, REQ_PERMISOS);
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (requestCode == REQ_PERMISOS) {
            if (tienePermisos()) prepararBluetooth();
            else aviso("Sin el permiso de Bluetooth la app no puede conectarse");
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQ_ACTIVAR_BT) {
            if (adapter.isEnabled()) cargarDispositivos();
            else aviso("Hay que activar el Bluetooth para usar la app");
        }
    }

    private void prepararBluetooth() {
        if (!adapter.isEnabled()) {
            startActivityForResult(new Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE), REQ_ACTIVAR_BT);
        } else {
            cargarDispositivos();
        }
    }

    private void cargarDispositivos() {
        dispositivos.clear();
        List<String> nombres = new ArrayList<>();
        Set<BluetoothDevice> emparejados = adapter.getBondedDevices();
        int seleccion = 0;
        if (emparejados != null) {
            for (BluetoothDevice d : emparejados) {
                String nombre = d.getName() != null ? d.getName() : "(sin nombre)";
                if (nombre.toUpperCase().contains("HC-05") || nombre.toUpperCase().contains("HC05")) {
                    seleccion = dispositivos.size();
                }
                dispositivos.add(d);
                nombres.add(nombre + "  [" + d.getAddress() + "]");
            }
        }
        if (nombres.isEmpty()) {
            nombres.add("Ningún dispositivo emparejado");
            aviso("Emparejá primero el HC-05 desde Ajustes > Bluetooth (PIN 1234 o 0000)");
        }
        ArrayAdapter<String> aa = new ArrayAdapter<>(this, android.R.layout.simple_spinner_item, nombres);
        aa.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        spDispositivos.setAdapter(aa);
        spDispositivos.setSelection(seleccion);
    }

    // =====================================================================
    // Conexión
    // =====================================================================

    private void alternarConexion() {
        if (conectado) {
            cerrarConexion();
            mostrarDesconectado("Desconectado");
            return;
        }
        if (!tienePermisos()) { pedirPermisos(); return; }
        if (!adapter.isEnabled()) { prepararBluetooth(); return; }
        if (dispositivos.isEmpty()) { cargarDispositivos(); return; }

        final BluetoothDevice dispositivo = dispositivos.get(spDispositivos.getSelectedItemPosition());
        btnConectar.setEnabled(false);
        tvConexion.setText("Conectando…");
        tvConexion.setTextColor(GRIS);

        new Thread(new Runnable() {
            @Override
            public void run() {
                final BluetoothSocket s = abrirSocket(dispositivo);
                if (s == null) {
                    ui.post(new Runnable() {
                        @Override
                        public void run() {
                            btnConectar.setEnabled(true);
                            mostrarDesconectado("No se pudo conectar. ¿Está encendido el HC-05?");
                        }
                    });
                    return;
                }
                try {
                    salida = s.getOutputStream();
                    InputStream entrada = s.getInputStream();
                    socket = s;
                    conectado = true;
                    ui.post(new Runnable() {
                        @Override
                        public void run() {
                            btnConectar.setEnabled(true);
                            btnConectar.setText("Desconectar");
                            tvConexion.setText("Conectado a " + dispositivo.getName());
                            tvConexion.setTextColor(VERDE);
                            registrar("— Conectado —");
                            ui.removeCallbacks(pedirEstado);
                            ui.post(pedirEstado);
                        }
                    });
                    leer(entrada);
                } catch (IOException e) {
                    cerrarConexion();
                    cerrarSilencioso(s);
                    ui.post(new Runnable() {
                        @Override
                        public void run() {
                            mostrarDesconectado("Error al abrir la conexión");
                        }
                    });
                }
            }
        }).start();
    }

    /** Intenta la conexión SPP estándar y, si falla, el canal 1 (habitual en HC-05). */
    private BluetoothSocket abrirSocket(BluetoothDevice d) {
        BluetoothSocket s = null;
        try {
            s = d.createRfcommSocketToServiceRecord(SPP_UUID);
            s.connect();
            return s;
        } catch (IOException e) {
            cerrarSilencioso(s);
        }
        try {
            Method m = d.getClass().getMethod("createRfcommSocket", int.class);
            s = (BluetoothSocket) m.invoke(d, 1);
            s.connect();
            return s;
        } catch (Exception e) {
            cerrarSilencioso(s);
            return null;
        }
    }

    private void leer(InputStream entrada) {
        BufferedReader br = new BufferedReader(new InputStreamReader(entrada, Charset.forName("ISO-8859-1")));
        try {
            String linea;
            while ((linea = br.readLine()) != null) {
                final String l = linea.trim();
                if (l.isEmpty()) continue;
                ui.post(new Runnable() {
                    @Override
                    public void run() {
                        procesarLinea(l);
                    }
                });
            }
        } catch (IOException ignorada) {
            // se cerró el socket o se perdió el enlace
        }
        perderConexion();
    }

    private void perderConexion() {
        if (!conectado) return;
        cerrarConexion();
        ui.post(new Runnable() {
            @Override
            public void run() {
                mostrarDesconectado("Se perdió la conexión");
                registrar("— Conexión perdida —");
            }
        });
    }

    private void cerrarConexion() {
        conectado = false;
        ui.removeCallbacks(pedirEstado);
        cerrarSilencioso(socket);
        socket = null;
        salida = null;
    }

    private static void cerrarSilencioso(BluetoothSocket s) {
        if (s == null) return;
        try {
            s.close();
        } catch (IOException ignorada) {
            // nada
        }
    }

    private void mostrarDesconectado(String texto) {
        btnConectar.setEnabled(true);
        btnConectar.setText("Conectar");
        tvConexion.setText(texto);
        tvConexion.setTextColor(ROJO);
    }

    private void enviar(final String comando) {
        if (!conectado || salida == null) {
            aviso("Primero conectate al HC-05");
            return;
        }
        if (!comando.equals("STATUS")) {
            if (comando.startsWith("PUERTA=")) registrar("> PUERTA=****");
            else if (comando.startsWith("PORTON=")) registrar("> PORTON=****");
            else registrar("> " + comando);
        }
        escritor.execute(new Runnable() {
            @Override
            public void run() {
                try {
                    OutputStream o = salida;
                    if (o == null) return;
                    o.write((comando + "\n").getBytes(Charset.forName("ISO-8859-1")));
                    o.flush();
                } catch (IOException e) {
                    perderConexion();
                }
            }
        });
    }

    // =====================================================================
    // Respuestas del Arduino
    // =====================================================================

    private void procesarLinea(String linea) {
        if (linea.startsWith("ST;")) {
            actualizarEstado(linea);
            return;
        }
        registrar("< " + linea);
        if (linea.startsWith("ALERTA") || linea.contains("Intento fallido") || linea.startsWith("ERR:")) {
            Toast.makeText(this, linea, Toast.LENGTH_LONG).show();
        }
    }

    /** Ejemplo: ST;T=24.5;H=48;CO2=612;R=1;RA=0;I=1;F=0;L=0000010;B=100,...;EXT=18-6;RG=06:00-06:10 */
    private void actualizarEstado(String linea) {
        String luces = null;
        String[] brillos = null;

        for (String parte : linea.split(";")) {
            int eq = parte.indexOf('=');
            if (eq < 0) continue;
            String k = parte.substring(0, eq);
            String v = parte.substring(eq + 1);

            switch (k) {
                case "T":
                    tvTemp.setText(v + " °C");
                    break;
                case "H":
                    tvHum.setText(v + " %");
                    break;
                case "CO2":
                    tvCo2.setText(v + " ppm");
                    break;
                case "R":
                    fijarSwitch(swRiego, v.equals("1"));
                    break;
                case "RA":
                    boolean regando = v.equals("1");
                    tvRiegoActivo.setText(regando ? "Regando ahora" : "En espera");
                    tvRiegoActivo.setTextColor(regando ? VERDE : GRIS);
                    break;
                case "I":
                    fijarSwitch(swIncendio, v.equals("1"));
                    break;
                case "F":
                    boolean fuego = v.equals("1");
                    tvFuego.setText(fuego ? "¡ACTIVADO!" : "Normal");
                    tvFuego.setTextColor(fuego ? ROJO : VERDE);
                    break;
                case "L":
                    luces = v;
                    break;
                case "B":
                    brillos = v.split(",");
                    break;
                case "EXT":
                    String[] e = v.split("-");
                    if (e.length == 2) {
                        if (!etExtOn.hasFocus()) etExtOn.setText(e[0]);
                        if (!etExtOff.hasFocus()) etExtOff.setText(e[1]);
                    }
                    break;
                case "RG":
                    String[] r = v.split("-");
                    if (r.length == 2) {
                        if (!etRiegoOn.hasFocus()) etRiegoOn.setText(r[0]);
                        if (!etRiegoOff.hasFocus()) etRiegoOff.setText(r[1]);
                    }
                    break;
                default:
                    break;
            }
        }

        if (luces != null) {
            for (int i = 0; i < 7 && i < luces.length(); i++) {
                boolean on = luces.charAt(i) == '1';
                String texto = on ? "ON" : "OFF";
                if (on && LUZ_PWM[i] && brillos != null && i < brillos.length) {
                    texto = brillos[i] + " %";
                }
                tvLuz[i].setText(texto);
                tvLuz[i].setTextColor(on ? VERDE : GRIS);
            }
        }
    }

    private void fijarSwitch(Switch sw, boolean valor) {
        actualizandoSwitches = true;
        sw.setChecked(valor);
        actualizandoSwitches = false;
    }

    // =====================================================================
    // Interfaz (construida por código: no hace falta ningún layout XML)
    // =====================================================================

    private View construirInterfaz() {
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Color.parseColor("#EEF2F7"));
        LinearLayout raiz = vertical();
        int p = dp(12);
        raiz.setPadding(p, p, p, p);
        scroll.addView(raiz);

        // ---------- Conexión ----------
        LinearLayout c = tarjeta(raiz, "Conexión Bluetooth");
        spDispositivos = new Spinner(this);
        c.addView(spDispositivos);
        LinearLayout filaCon = horizontal();
        btnConectar = boton("Conectar", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                alternarConexion();
            }
        });
        Button btnRecargar = boton("Actualizar lista", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                if (tienePermisos()) prepararBluetooth();
                else pedirPermisos();
            }
        });
        filaCon.addView(btnConectar, peso());
        filaCon.addView(btnRecargar, peso());
        c.addView(filaCon);
        tvConexion = texto("Desconectado", 14, false);
        tvConexion.setTextColor(ROJO);
        c.addView(tvConexion);

        // ---------- Sensores ----------
        LinearLayout s = tarjeta(raiz, "Sensores");
        tvTemp = filaValor(s, "Temperatura");
        tvHum = filaValor(s, "Humedad");
        tvCo2 = filaValor(s, "CO₂ estimado");
        s.addView(boton("Actualizar ahora", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                enviar("STATUS");
            }
        }));

        // ---------- Iluminación ----------
        LinearLayout l = tarjeta(raiz, "Iluminación");
        for (int i = 0; i < 7; i++) {
            final int n = i + 1;
            LinearLayout fila = horizontal();
            fila.setGravity(Gravity.CENTER_VERTICAL);
            TextView nombre = texto(AMBIENTES[i], 15, false);
            fila.addView(nombre, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1.4f));
            tvLuz[i] = texto("—", 14, true);
            fila.addView(tvLuz[i], new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 0.8f));
            fila.addView(botonChico("OFF", "L" + n + "OFF"));
            fila.addView(botonChico("ON", "L" + n + "ON"));
            if (LUZ_PWM[i]) {
                fila.addView(botonChico("−", "L" + n + "-"));
                fila.addView(botonChico("+", "L" + n + "+"));
            } else {
                View hueco = new View(this);
                fila.addView(hueco, new LinearLayout.LayoutParams(dp(96), 1));
            }
            l.addView(fila);
        }
        TextView notaExt = texto("La luz exterior sigue el horario programado; "
                + "fuera de él el Arduino la vuelve a apagar.", 12, false);
        notaExt.setTextColor(GRIS);
        l.addView(notaExt);

        // ---------- Accesos ----------
        LinearLayout a = tarjeta(raiz, "Accesos");
        etClave = campo("Clave de 4 dígitos", InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_VARIATION_PASSWORD);
        etClave.setFilters(new InputFilter[]{new InputFilter.LengthFilter(4)});
        a.addView(etClave);
        LinearLayout filaAcc = horizontal();
        filaAcc.addView(boton("Abrir puerta sala", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                enviarClave("PUERTA=");
            }
        }), peso());
        filaAcc.addView(boton("Abrir portón", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                enviarClave("PORTON=");
            }
        }), peso());
        a.addView(filaAcc);

        // ---------- Riego ----------
        LinearLayout r = tarjeta(raiz, "Riego");
        swRiego = new Switch(this);
        swRiego.setText("Riego automático habilitado");
        swRiego.setOnCheckedChangeListener(new CompoundButton.OnCheckedChangeListener() {
            @Override
            public void onCheckedChanged(CompoundButton b, boolean marcado) {
                if (!actualizandoSwitches) enviar(marcado ? "RIEGOON" : "RIEGOOFF");
            }
        });
        r.addView(swRiego);
        tvRiegoActivo = filaValor(r, "Estado");
        LinearLayout filaRiego = horizontal();
        etRiegoOn = campo("Inicio 06:00", InputType.TYPE_CLASS_DATETIME | InputType.TYPE_DATETIME_VARIATION_TIME);
        etRiegoOff = campo("Fin 06:10", InputType.TYPE_CLASS_DATETIME | InputType.TYPE_DATETIME_VARIATION_TIME);
        filaRiego.addView(etRiegoOn, peso());
        filaRiego.addView(etRiegoOff, peso());
        r.addView(filaRiego);
        r.addView(boton("Guardar horario de riego", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                String on = normalizarHora(etRiegoOn.getText().toString());
                String off = normalizarHora(etRiegoOff.getText().toString());
                if (on == null || off == null) {
                    aviso("Usá el formato HH:MM, por ejemplo 06:00");
                    return;
                }
                enviar("SET_RIEGO=" + on + "," + off);
                limpiarFoco();
            }
        }));

        // ---------- Luz exterior ----------
        LinearLayout e = tarjeta(raiz, "Horario luz exterior");
        LinearLayout filaExt = horizontal();
        etExtOn = campo("Enciende (hora)", InputType.TYPE_CLASS_NUMBER);
        etExtOff = campo("Apaga (hora)", InputType.TYPE_CLASS_NUMBER);
        etExtOn.setFilters(new InputFilter[]{new InputFilter.LengthFilter(2)});
        etExtOff.setFilters(new InputFilter[]{new InputFilter.LengthFilter(2)});
        filaExt.addView(etExtOn, peso());
        filaExt.addView(etExtOff, peso());
        e.addView(filaExt);
        e.addView(boton("Guardar horario exterior", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                Integer h1 = hora(etExtOn.getText().toString());
                Integer h2 = hora(etExtOff.getText().toString());
                if (h1 == null || h2 == null) {
                    aviso("Ingresá horas entre 0 y 23");
                    return;
                }
                enviar("SET_EXT=" + h1 + "," + h2);
                limpiarFoco();
            }
        }));

        // ---------- Antincendios ----------
        LinearLayout f = tarjeta(raiz, "Antincendios");
        swIncendio = new Switch(this);
        swIncendio.setText("Sistema antincendios habilitado");
        swIncendio.setOnCheckedChangeListener(new CompoundButton.OnCheckedChangeListener() {
            @Override
            public void onCheckedChanged(CompoundButton b, boolean marcado) {
                if (!actualizandoSwitches) enviar(marcado ? "INCON" : "INCOFF");
            }
        });
        f.addView(swIncendio);
        tvFuego = filaValor(f, "Relé antincendios");

        // ---------- Consola ----------
        LinearLayout k = tarjeta(raiz, "Consola");
        scrollLog = new ScrollView(this);
        tvLog = new TextView(this);
        tvLog.setTypeface(Typeface.MONOSPACE);
        tvLog.setTextSize(12);
        tvLog.setTextColor(Color.parseColor("#D7E3F0"));
        tvLog.setPadding(dp(8), dp(8), dp(8), dp(8));
        scrollLog.setBackgroundColor(Color.parseColor("#1B2733"));
        scrollLog.addView(tvLog);
        k.addView(scrollLog, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(180)));
        LinearLayout filaCmd = horizontal();
        etComando = campo("Comando manual (ej: STATUS)", InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS);
        filaCmd.addView(etComando, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 2f));
        filaCmd.addView(boton("Enviar", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                String cmd = etComando.getText().toString().trim();
                if (!cmd.isEmpty()) {
                    enviar(cmd);
                    etComando.setText("");
                }
            }
        }), peso());
        k.addView(filaCmd);

        return scroll;
    }

    private void enviarClave(String prefijo) {
        String clave = etClave.getText().toString();
        if (clave.length() != 4) {
            aviso("La clave tiene 4 dígitos");
            return;
        }
        enviar(prefijo + clave);
        etClave.setText("");
    }

    // ---------- Utilidades ----------

    /** Acepta "6:0", "06:00", "6:05"... y devuelve "HH:MM", o null si no es válida. */
    private static String normalizarHora(String t) {
        String[] p = t.trim().split(":");
        if (p.length != 2) return null;
        try {
            int h = Integer.parseInt(p[0].trim());
            int m = Integer.parseInt(p[1].trim());
            if (h < 0 || h > 23 || m < 0 || m > 59) return null;
            return String.format(java.util.Locale.US, "%02d:%02d", h, m);
        } catch (NumberFormatException e) {
            return null;
        }
    }

    private static Integer hora(String t) {
        try {
            int h = Integer.parseInt(t.trim());
            return (h >= 0 && h <= 23) ? h : null;
        } catch (NumberFormatException e) {
            return null;
        }
    }

    private void limpiarFoco() {
        View v = getCurrentFocus();
        if (v != null) v.clearFocus();
    }

    private void registrar(String linea) {
        CharSequence actual = tvLog.getText();
        String nuevo = actual.length() > 6000
                ? actual.subSequence(actual.length() - 4000, actual.length()).toString()
                : actual.toString();
        tvLog.setText(nuevo + (nuevo.isEmpty() ? "" : "\n") + linea);
        scrollLog.post(new Runnable() {
            @Override
            public void run() {
                scrollLog.fullScroll(View.FOCUS_DOWN);
            }
        });
    }

    private void aviso(String t) {
        Toast.makeText(this, t, Toast.LENGTH_LONG).show();
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }

    private LinearLayout vertical() {
        LinearLayout ll = new LinearLayout(this);
        ll.setOrientation(LinearLayout.VERTICAL);
        return ll;
    }

    private LinearLayout horizontal() {
        LinearLayout ll = new LinearLayout(this);
        ll.setOrientation(LinearLayout.HORIZONTAL);
        return ll;
    }

    private LinearLayout.LayoutParams peso() {
        return new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
    }

    private LinearLayout tarjeta(LinearLayout padre, String titulo) {
        LinearLayout t = vertical();
        GradientDrawable fondo = new GradientDrawable();
        fondo.setColor(Color.WHITE);
        fondo.setCornerRadius(dp(10));
        t.setBackground(fondo);
        t.setPadding(dp(14), dp(10), dp(14), dp(12));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = dp(12);
        padre.addView(t, lp);

        TextView tv = texto(titulo, 17, true);
        tv.setTextColor(AZUL);
        tv.setPadding(0, 0, 0, dp(6));
        t.addView(tv);
        return t;
    }

    private TextView texto(String t, int sp, boolean negrita) {
        TextView tv = new TextView(this);
        tv.setText(t);
        tv.setTextSize(sp);
        tv.setTextColor(Color.parseColor("#212121"));
        if (negrita) tv.setTypeface(Typeface.DEFAULT_BOLD);
        return tv;
    }

    private TextView filaValor(LinearLayout padre, String etiqueta) {
        LinearLayout fila = horizontal();
        fila.setPadding(0, dp(3), 0, dp(3));
        fila.addView(texto(etiqueta, 15, false), peso());
        TextView valor = texto("—", 15, true);
        fila.addView(valor);
        padre.addView(fila);
        return valor;
    }

    private Button boton(String t, View.OnClickListener click) {
        Button b = new Button(this);
        b.setText(t);
        b.setAllCaps(false);
        b.setOnClickListener(click);
        return b;
    }

    private Button botonChico(String t, final String comando) {
        Button b = boton(t, new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                enviar(comando);
            }
        });
        b.setMinWidth(0);
        b.setMinimumWidth(0);
        b.setPadding(0, 0, 0, 0);
        b.setLayoutParams(new LinearLayout.LayoutParams(dp(48), dp(44)));
        return b;
    }

    private EditText campo(String pista, int tipo) {
        EditText et = new EditText(this);
        et.setHint(pista);
        et.setInputType(tipo);
        et.setSingleLine(true);
        return et;
    }
}
